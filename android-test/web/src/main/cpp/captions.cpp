#include <jni.h>
#include <whisper.h>
#include <vector>
#include <string>
#include <cmath>
#define JNI_CC(name) extern "C" JNIEXPORT
JNI_CC(open) jlong JNICALL Java_tv_cove_browser_CaptionService_openModel(JNIEnv* e,jclass,jstring path){
    auto p=e->GetStringUTFChars(path,nullptr);
    if(!p)return 0;
    auto cfg=whisper_context_default_params();
    cfg.use_gpu=false;
    auto ctx=whisper_init_from_file_with_params(p,cfg);
    e->ReleaseStringUTFChars(path,p);
    return reinterpret_cast<jlong>(ctx);
}
JNI_CC(close) void JNICALL Java_tv_cove_browser_CaptionService_closeModel(JNIEnv*,jclass,jlong h){
    whisper_free(reinterpret_cast<whisper_context*>(h));
}
JNI_CC(run) jbyteArray JNICALL Java_tv_cove_browser_CaptionService_english(JNIEnv* e,jclass,jlong h,jshortArray pcm){
    auto ctx=reinterpret_cast<whisper_context*>(h);
    int n=e->GetArrayLength(pcm);
    if(!ctx||n!=64000)return nullptr;
    std::vector<float> samples(n);
    auto src=e->GetShortArrayElements(pcm,nullptr);
    if(!src)return nullptr;
    double power=0;
    for(int i=0;i<n;i++){float x=src[i]/32768.f;samples[i]=x;power+=x*x;}
    e->ReleaseShortArrayElements(pcm,src,JNI_ABORT);
    std::string text;
    if(power>n*.000004){
        auto p=whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
        p.n_threads=2;p.language="auto";p.translate=true;p.no_context=true;
        p.single_segment=true;p.no_timestamps=true;p.audio_ctx=256;
        p.print_realtime=p.print_progress=p.print_timestamps=false;
        p.temperature_inc=0;p.max_tokens=56;p.greedy.best_of=1;
        if(whisper_full(ctx,p,samples.data(),n)!=0)return nullptr;
        for(int i=0;i<whisper_full_n_segments(ctx);i++)text+=whisper_full_get_segment_text(ctx,i);
    }
    auto result=e->NewByteArray(text.size());
    if(result&&!text.empty())e->SetByteArrayRegion(result,0,text.size(),reinterpret_cast<const jbyte*>(text.data()));
    return result;
}
