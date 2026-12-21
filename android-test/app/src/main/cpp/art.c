#include <jni.h>
JNIEXPORT jint JNICALL Java_tv_cove_home_ArtPolicy_bands(JNIEnv *env,jclass cls,jintArray src){
    if(!src||(*env)->GetArrayLength(env,src)<5152)return 0;
    jint *p=(*env)->GetPrimitiveArrayCritical(env,src,0);
    if(!p)return 0;
    for(int i=0;i<32;i++){
        unsigned r=0,g=0,b=0;
        for(int y=0;y<8;y++)for(int x=0;x<20;x++){
            unsigned c=p[(i>>4)*2560+(i&15)*20+y*320+x];
            r+=(c>>16)&255;g+=(c>>8)&255;b+=c&255;
        }
        p[5120+i]=0xff000000u|((r/160)<<16)|((g/160)<<8)|(b/160);
    }
    (*env)->ReleasePrimitiveArrayCritical(env,src,p,0);
    return 1;
}
