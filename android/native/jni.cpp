#include <jni.h>
#include <unistd.h>
#include <cerrno>
#include <stdexcept>
#include <string>
#include "diagnostic.hpp"
extern "C" JNIEXPORT jstring JNICALL Java_org_androidlegacy_don_MainActivity_nativeProbe(JNIEnv* env,jclass,jint fd,jint limit){
    try{
        auto read=[fd](std::uint64_t off,std::uint8_t* dst,std::size_t n){
            while(n){
                auto got=pread(fd,dst,n,static_cast<off_t>(off));
                if(got<0&&errno==EINTR)continue;
                if(got<=0)throw std::runtime_error("Cannot seek/read file. Select a local extracted ISO or ELF.");
                dst+=got;off+=got;n-=got;
            }
        };
        auto result=al64::diagnose(read,static_cast<unsigned>(limit));
        return env->NewStringUTF(result.c_str());
    }catch(const std::exception& ex){
        std::string msg="Error: ";msg+=ex.what();return env->NewStringUTF(msg.c_str());
    }
}

#include "game_session.hpp"
#include <memory>
namespace {
struct OwnedFd {
    int fd;
    explicit OwnedFd(int original):fd(dup(original)){if(fd<0)throw std::runtime_error("Cannot duplicate ISO descriptor");}
    ~OwnedFd(){close(fd);}
    OwnedFd(const OwnedFd&)=delete;
    OwnedFd& operator=(const OwnedFd&)=delete;
};
struct Session {
    OwnedFd fd;
    al64::GameSession game;
    explicit Session(int original):fd(original),game([this](std::uint64_t off,std::uint8_t* dst,std::size_t n){
        while(n){auto got=pread(fd.fd,dst,n,static_cast<off_t>(off));if(got<0&&errno==EINTR)continue;if(got<=0)throw std::runtime_error("Cannot read local ISO");dst+=got;off+=got;n-=got;}
    }){}
};
Session& session(jlong h){if(!h)throw std::invalid_argument("No runtime session");return *reinterpret_cast<Session*>(h);}
void java_error(JNIEnv* env,const char* msg){if(!env->ExceptionCheck())env->ThrowNew(env->FindClass("java/lang/IllegalStateException"),msg);}
}
extern "C" JNIEXPORT jlong JNICALL Java_org_androidlegacy_don_MainActivity_nativeOpen(JNIEnv* env,jclass,jint fd){
    try{return reinterpret_cast<jlong>(new Session(fd));}catch(const std::exception& e){java_error(env,e.what());return 0;}
}
extern "C" JNIEXPORT jstring JNICALL Java_org_androidlegacy_don_MainActivity_nativeRun(JNIEnv* env,jclass,jlong h,jint count,jint buttons){
    try{auto& g=session(h).game;g.set_buttons(std::uint16_t(buttons));if(g.run(unsigned(count)))return nullptr;return env->NewStringUTF(g.fault().c_str());}catch(const std::exception& e){java_error(env,e.what());return nullptr;}
}
extern "C" JNIEXPORT jintArray JNICALL Java_org_androidlegacy_don_MainActivity_nativeFrame(JNIEnv* env,jclass,jlong h){
    try{auto f=session(h).game.frame();if(f.argb.empty())return nullptr;
        jintArray out=env->NewIntArray(jsize(f.argb.size()+2));if(!out)return nullptr;
        jint dims[]={jint(f.width),jint(f.height)};env->SetIntArrayRegion(out,0,2,dims);
        std::vector<jint> pixels(f.argb.size());static_assert(sizeof(jint)==sizeof(std::uint32_t));std::memcpy(pixels.data(),f.argb.data(),f.argb.size()*4);
        env->SetIntArrayRegion(out,2,jsize(pixels.size()),pixels.data());return out;
    }catch(const std::exception& e){java_error(env,e.what());return nullptr;}
}
extern "C" JNIEXPORT jshortArray JNICALL Java_org_androidlegacy_don_MainActivity_nativeAudio(JNIEnv* env,jclass,jlong h){
    try{auto pcm=session(h).game.audio();if(pcm.empty())return nullptr;jshortArray out=env->NewShortArray(jsize(pcm.size()));if(out)env->SetShortArrayRegion(out,0,jsize(pcm.size()),pcm.data());return out;}catch(const std::exception& e){java_error(env,e.what());return nullptr;}
}
extern "C" JNIEXPORT void JNICALL Java_org_androidlegacy_don_MainActivity_nativeClose(JNIEnv*,jclass,jlong h){delete reinterpret_cast<Session*>(h);}
