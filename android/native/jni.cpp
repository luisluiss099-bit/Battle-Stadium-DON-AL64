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
