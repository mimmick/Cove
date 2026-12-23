package tv.cove.browser;

// TV remotes vary in their repeat delay. Key transitions control the animation.
final class RemoteMotion {
    private long start,last;
    private int key;
    void press(int code,long time){key=code;start=last=time;}
    void release(int code){if(key==code)stop();}
    void stop(){key=0;}
    int direction(){return key;}
    float distance(long time){
        if(key==0||time<=last)return 0;
        // Keep real-time speed when loading or video lowers the frame rate. Bound only a full stall.
        long dt=Math.min(100,time-last);
        last=time;
        if(time-start<=80)return 0;
        float ramp=Math.min(1f,(time-start-80)/330f);
        return dt*(.18f+.92f*ramp);
    }
}
