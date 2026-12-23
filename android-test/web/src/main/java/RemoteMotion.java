package tv.cove.browser;

// TV remotes vary in their repeat delay. Key transitions control the animation.
final class RemoteMotion {
    private final FramePace pace=new FramePace();
    private long last;
    private float held;
    private int key;
    void press(int code,long time){key=code;last=time;held=0;pace.reset();}
    void release(int code){if(key==code)stop();}
    void stop(){key=0;}
    int direction(){return key;}
    float distance(long time){
        if(key==0||time<=last)return 0;
        long gap=time-last;
        last=time;
        float dt=pace.next(gap);
        // Count a stall as one slow frame. The key may already be up, with its release still queued,
        // so a stall must neither start the glide nor jump it to full speed.
        held+=Math.min(FramePace.LIMIT,gap);
        if(held<=80)return 0;
        float ramp=Math.min(1f,(held-80)/330f);
        return dt*(.18f+.92f*ramp);
    }
}
