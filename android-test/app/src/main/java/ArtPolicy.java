package tv.cove.home;
final class ArtPolicy {
    static boolean nativeReady;
    static{try{System.loadLibrary("coveart");nativeReady=true;}catch(UnsatisfiedLinkError ignored){}}
    private static native int bands(int[] pixels);
    static void edgeColors(int[] p){
        if(nativeReady&&bands(p)==1)return;
        for(int i=0;i<32;i++){
            int r=0,g=0,b=0;
            for(int y=0;y<8;y++)for(int x=0;x<20;x++){
                int c=p[(i>>4)*2560+(i&15)*20+y*320+x];
                r+=(c>>16)&255;g+=(c>>8)&255;b+=c&255;
            }
            p[5120+i]=0xff000000|((r/160)<<16)|((g/160)<<8)|(b/160);
        }
    }
}
