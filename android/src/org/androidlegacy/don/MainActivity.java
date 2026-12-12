package org.androidlegacy.don;
import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.net.Uri;
import android.widget.*;
import android.graphics.Typeface;
import android.view.View;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;

public final class MainActivity extends Activity {
    static { System.loadLibrary("don_al64"); }
    private static native String nativeProbe(int fd,int maxSteps);
    private TextView log;
    private Button choose;
    private boolean busy;
    @Override public void onCreate(Bundle state){
        super.onCreate(state);
        LinearLayout root=new LinearLayout(this);root.setOrientation(LinearLayout.VERTICAL);
        int p=(int)(16*getResources().getDisplayMetrics().density);root.setPadding(p,p,p,p);
        TextView heading=new TextView(this);heading.setText("Battle Stadium D.O.N AL64");heading.setTextSize(22);heading.setTypeface(null,Typeface.BOLD);root.addView(heading);
        TextView info=new TextView(this);info.setText("v0.0.18 • Diagnóstico ARM64\nNão é um jogo jogável. Selecione sua ISO PS2 original descompactada ou o ELF SLPS_256.75. Processamento local, sem envio de arquivos.");root.addView(info);
        choose=new Button(this);choose.setText("Selecionar ISO / ELF");root.addView(choose);
        choose.setOnClickListener(new View.OnClickListener(){public void onClick(View v){if(!busy){Intent i=new Intent(Intent.ACTION_OPEN_DOCUMENT);i.addCategory(Intent.CATEGORY_OPENABLE);i.setType("*/*");startActivityForResult(i,1);}}});
        Button copy=new Button(this);copy.setText("Copiar log");root.addView(copy);
        copy.setOnClickListener(new View.OnClickListener(){public void onClick(View v){ClipboardManager c=(ClipboardManager)getSystemService(Context.CLIPBOARD_SERVICE);c.setPrimaryClip(ClipData.newPlainText("AL64 log",log.getText()));}});
        ScrollView scroll=new ScrollView(this);log=new TextView(this);log.setTypeface(Typeface.MONOSPACE);log.setText("Aguardando arquivo original.");log.setTextIsSelectable(true);scroll.addView(log);root.addView(scroll,new LinearLayout.LayoutParams(-1,0,1));
        setContentView(root);
    }
    @Override protected void onActivityResult(int request,int result,Intent data){
        super.onActivityResult(request,result,data);
        if(request!=1||result!=RESULT_OK||data==null||data.getData()==null||busy)return;
        Uri uri=data.getData();busy=true;choose.setEnabled(false);log.setText("Carregando arquivo e executando diagnóstico...");
        new Thread(new Runnable(){public void run(){
            String output;
            try(ParcelFileDescriptor fd=getContentResolver().openFileDescriptor(uri,"r")){
                if(fd==null)throw new IllegalStateException("Arquivo indisponível");
                output=nativeProbe(fd.getFd(),10000000);
            }catch(Exception ex){output="Erro: "+ex.getMessage();}
            final String message=output;
            runOnUiThread(new Runnable(){public void run(){if(!isDestroyed()){log.setText(message);busy=false;choose.setEnabled(true);}}});
        }},"al64-probe").start();
    }
}
