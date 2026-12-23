package tv.cove.browser;

// Where the remote cursor is. Plain arithmetic with no Android calls, so any thread can run it under a lock.
final class CursorPath {
    // A release delivered later than this is applied at the moment the button really came up.
    static final long LATE=32;
    // Scrolling reaches the page through the main thread. Never save up more than one slow frame of it.
    static final float SCROLL=66;
    private static final int KEPT=64;
    private final float density;
    private final RemoteMotion motion=new RemoteMotion();
    private final FramePace pace=new FramePace();
    private final long[] when=new long[KEPT];
    private final float[] pastX=new float[KEPT],pastY=new float[KEPT];
    private int count;
    private long last;
    private float maxX,maxY,slipX,slipY,tiltX,tiltY,tiltScroll,heldSeconds;
    private boolean pad,scroll,full;
    float x,y,scrollX,scrollY;
    CursorPath(float density){this.density=density;}
    float shownX(){return x+slipX;}
    float shownY(){return y+slipY;}
    boolean moving(){return pad||motion.direction()!=0;}
    boolean busy(){return moving()||slipX!=0||slipY!=0;}
    int direction(){return motion.direction();}
    void bounds(float width,float height){
        maxX=Math.max(0,width);maxY=Math.max(0,height);place(x,y);
    }
    void place(float nx,float ny){
        x=Math.min(maxX,Math.max(0,nx));y=Math.min(maxY,Math.max(0,ny));slipX=slipY=0;
    }
    void press(int key,long now,boolean scrolling,boolean fullscreen){
        scroll=scrolling;full=fullscreen;pad=false;
        step(key,8);
        motion.press(key,now);begin(now);
    }
    void tilt(float ax,float ay,float axis,long now,boolean fullscreen){
        if(!pad){motion.stop();pad=true;full=fullscreen;heldSeconds=0;pace.reset();begin(now);}
        if(ax*tiltX+ay*tiltY<=0)heldSeconds=0;
        tiltX=ax;tiltY=ay;tiltScroll=axis;
    }
    // The main thread may hear about a release late, after the cursor has run on. Return to where it was then.
    void stop(long at,long now){
        if(!moving())return;
        motion.stop();pad=false;tiltX=tiltY=tiltScroll=0;scrollX=scrollY=0;
        if(now-at<=LATE)return;
        int i=count-1,oldest=Math.max(0,count-KEPT);
        while(i>oldest&&when[i%KEPT]>at)i--;
        float fromX=shownX(),fromY=shownY();
        x=pastX[i%KEPT];y=pastY[i%KEPT];slipX=fromX-x;slipY=fromY-y;
    }
    // While the main thread is stuck nobody can say whether the button is still down, so wait after a moment.
    void frame(long now,boolean waiting){
        float gap=Math.min(FramePace.LIMIT,Math.max(0,now-last));
        if(now>last)last=now;
        float keep=Math.max(0,1-gap/45);
        slipX=Math.abs(slipX*keep)<1?0:slipX*keep;slipY=Math.abs(slipY*keep)<1?0:slipY*keep;
        if(pad){
            float dt=pace.next(gap)/1000;
            if(waiting)return;
            float t=heldSeconds/.65f,step=(340f+420f*t*t*(3-2*t))*dt;
            move(tiltX*step,tiltY*step);heldSeconds=Math.min(.65f,heldSeconds+dt);
            if(!full)scroll(0,tiltScroll*dt*1050);
        }else if(motion.direction()!=0){
            float step=motion.distance(now);
            if(!waiting&&step>0)step(motion.direction(),step);
        }
        if(moving())keep(now);
    }
    private void begin(long now){last=now;count=0;keep(now);}
    private void keep(long now){int i=count++%KEPT;when[i]=now;pastX[i]=x;pastY[i]=y;}
    private void step(int key,float dp){
        float dx=key==21?-dp:key==22?dp:0,dy=key==19?-dp:key==20?dp:0;
        if(scroll)scroll(dx*1.5f,dy*1.5f);else move(dx,dy);
    }
    private void move(float dx,float dy){
        float nx=x+dx*density,ny=y+dy*density;
        x=Math.min(maxX,Math.max(0,nx));y=Math.min(maxY,Math.max(0,ny));
        if(!full)scroll((nx-x)/density,(ny-y)/density);
    }
    private void scroll(float dx,float dy){
        scrollX=Math.max(-SCROLL,Math.min(SCROLL,scrollX+dx));
        scrollY=Math.max(-SCROLL,Math.min(SCROLL,scrollY+dy));
    }
}
