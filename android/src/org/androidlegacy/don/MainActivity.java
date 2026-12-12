package org.androidlegacy.don;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.net.Uri;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.*;
import java.util.concurrent.atomic.AtomicBoolean;

/** Development frontend. It does not assert that the game is playable. */
public final class MainActivity extends Activity {
    static { System.loadLibrary("don_al64"); }
    private static native long nativeOpen(int fd);
    private static native String nativeRun(long handle,int maxSteps,int buttons);
    private static native int[] nativeFrame(long handle);
    private static native short[] nativeAudio(long handle);
    private static native void nativeClose(long handle);
    private final AtomicBoolean framePending=new AtomicBoolean(false);
    private volatile boolean alive=true,paused=false,busy=false;
    private volatile int touchMask=0,keyMask=0,axisMask=0;
    private ImageView screen;
    private TextView status;
    private Button choose;
    private Bitmap bitmap;
    private Button pad(String label,final int mask){
        Button b=new Button(this);b.setText(label);b.setTextSize(14);b.setMinWidth(0);b.setMinimumWidth(0);b.setPadding(4,0,4,0);
        b.setOnTouchListener(new View.OnTouchListener(){@Override public boolean onTouch(View v,MotionEvent event){switch(event.getActionMasked()){
            case MotionEvent.ACTION_DOWN:touchMask|=mask;v.setPressed(true);return true;
            case MotionEvent.ACTION_UP:case MotionEvent.ACTION_CANCEL:touchMask&=~mask;v.setPressed(false);return true;
            default:return true;
        }}});return b;
    }
    private LinearLayout row(){LinearLayout r=new LinearLayout(this);r.setOrientation(LinearLayout.HORIZONTAL);r.setGravity(Gravity.CENTER);return r;}
    private void add(LinearLayout r,Button b){r.addView(b,new LinearLayout.LayoutParams(0,-2,1));}
    @Override public void onCreate(Bundle state){
        super.onCreate(state);getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout root=new LinearLayout(this);root.setOrientation(LinearLayout.VERTICAL);root.setBackgroundColor(0xff101010);
        choose=new Button(this);choose.setText("Selecionar ISO PS2 original");root.addView(choose);
        choose.setOnClickListener(new View.OnClickListener(){@Override public void onClick(View v){if(!busy){Intent i=new Intent(Intent.ACTION_OPEN_DOCUMENT);i.addCategory(Intent.CATEGORY_OPENABLE);i.setType("*/*");startActivityForResult(i,1);}}});
        status=new TextView(this);status.setTextColor(0xffeeeeee);status.setText("AL64 • execução experimental, não validada como jogo completo. ISO local descompactada.");root.addView(status);
        screen=new ImageView(this);screen.setScaleType(ImageView.ScaleType.FIT_CENTER);screen.setBackgroundColor(0xff000000);root.addView(screen,new LinearLayout.LayoutParams(-1,0,1));
        LinearLayout shoulders=row();add(shoulders,pad("L1",0x0400));add(shoulders,pad("L2",0x0100));add(shoulders,pad("SELECT",1));add(shoulders,pad("START",8));add(shoulders,pad("R2",0x0200));add(shoulders,pad("R1",0x0800));root.addView(shoulders);
        LinearLayout controls=row();add(controls,pad("←",0x80));add(controls,pad("↑",0x10));add(controls,pad("↓",0x40));add(controls,pad("→",0x20));add(controls,pad("□",0x8000));add(controls,pad("△",0x1000));add(controls,pad("×",0x4000));add(controls,pad("○",0x2000));root.addView(controls);
        setContentView(root);
    }
    private static int keyBit(int key){switch(key){
        case KeyEvent.KEYCODE_DPAD_UP:return 0x10;case KeyEvent.KEYCODE_DPAD_RIGHT:return 0x20;case KeyEvent.KEYCODE_DPAD_DOWN:return 0x40;case KeyEvent.KEYCODE_DPAD_LEFT:return 0x80;
        case KeyEvent.KEYCODE_BUTTON_A:return 0x4000;case KeyEvent.KEYCODE_BUTTON_B:return 0x2000;case KeyEvent.KEYCODE_BUTTON_X:return 0x8000;case KeyEvent.KEYCODE_BUTTON_Y:return 0x1000;
        case KeyEvent.KEYCODE_BUTTON_L1:return 0x0400;case KeyEvent.KEYCODE_BUTTON_R1:return 0x0800;case KeyEvent.KEYCODE_BUTTON_L2:return 0x0100;case KeyEvent.KEYCODE_BUTTON_R2:return 0x0200;
        case KeyEvent.KEYCODE_BUTTON_START:return 8;case KeyEvent.KEYCODE_BUTTON_SELECT:return 1;case KeyEvent.KEYCODE_BUTTON_THUMBL:return 2;case KeyEvent.KEYCODE_BUTTON_THUMBR:return 4;default:return 0;
    }}
    @Override public boolean dispatchKeyEvent(KeyEvent event){int mask=keyBit(event.getKeyCode());if(mask!=0&&busy){if(event.getAction()==KeyEvent.ACTION_DOWN)keyMask|=mask;else if(event.getAction()==KeyEvent.ACTION_UP)keyMask&=~mask;return true;}return super.dispatchKeyEvent(event);}
    @Override public boolean onGenericMotionEvent(MotionEvent e){if(busy&&(e.getSource()&android.view.InputDevice.SOURCE_JOYSTICK)==android.view.InputDevice.SOURCE_JOYSTICK){float x=e.getAxisValue(MotionEvent.AXIS_HAT_X),y=e.getAxisValue(MotionEvent.AXIS_HAT_Y);axisMask=(x<-.5f?0x80:x>.5f?0x20:0)|(y<-.5f?0x10:y>.5f?0x40:0);return true;}return super.onGenericMotionEvent(e);}
    @Override protected void onPause(){paused=true;touchMask=keyMask=axisMask=0;super.onPause();}
    @Override protected void onResume(){super.onResume();paused=false;}
    @Override protected void onDestroy(){alive=false;super.onDestroy();}
    private void showFrame(final int[] frame){if(frame==null||!framePending.compareAndSet(false,true))return;runOnUiThread(new Runnable(){@Override public void run(){try{if(!alive)return;int w=frame[0],h=frame[1];if(bitmap==null||bitmap.getWidth()!=w||bitmap.getHeight()!=h){bitmap=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);screen.setImageBitmap(bitmap);status.setText("AL64 • execução experimental");}bitmap.setPixels(frame,2,w,0,0,w,h);screen.invalidate();}finally{framePending.set(false);}}});}
    private AudioTrack openAudio(){try{int min=AudioTrack.getMinBufferSize(48000,AudioFormat.CHANNEL_OUT_STEREO,AudioFormat.ENCODING_PCM_16BIT);if(min<=0)return null;
        AudioTrack a=new AudioTrack.Builder().setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build()).setAudioFormat(new AudioFormat.Builder().setSampleRate(48000).setEncoding(AudioFormat.ENCODING_PCM_16BIT).setChannelMask(AudioFormat.CHANNEL_OUT_STEREO).build()).setBufferSizeInBytes(Math.max(min,16384)).setTransferMode(AudioTrack.MODE_STREAM).build();if(a.getState()!=AudioTrack.STATE_INITIALIZED){a.release();return null;}a.play();return a;}catch(RuntimeException e){return null;}}
    @Override protected void onActivityResult(int request,int result,Intent data){
        super.onActivityResult(request,result,data);if(request!=1||result!=RESULT_OK||data==null||data.getData()==null||busy)return;
        final Uri uri=data.getData();busy=true;choose.setEnabled(false);status.setText("Inicializando ISO local…");touchMask=keyMask=axisMask=0;
        new Thread(new Runnable(){@Override public void run(){long handle=0;AudioTrack audio=null;String message="Sessão encerrada.";
            try(ParcelFileDescriptor fd=getContentResolver().openFileDescriptor(uri,"r")){
                if(fd==null)throw new IllegalStateException("Arquivo indisponível");handle=nativeOpen(fd.getFd());audio=openAudio();
                while(alive){if(paused){Thread.sleep(25);continue;}
                    String fault=nativeRun(handle,500000,touchMask|keyMask|axisMask);if(!framePending.get())showFrame(nativeFrame(handle));
                    short[] samples=nativeAudio(handle);if(audio!=null&&samples!=null)audio.write(samples,0,samples.length,AudioTrack.WRITE_NON_BLOCKING);
                    if(fault!=null){message=fault;break;}
                }
            }catch(Exception e){message="Erro: "+e.getMessage();}finally{if(handle!=0)nativeClose(handle);if(audio!=null){audio.release();}}
            final String msg=message;runOnUiThread(new Runnable(){@Override public void run(){if(alive){busy=false;choose.setEnabled(true);status.setText(msg);}}});
        }},"AL64-runtime").start();
    }
}
