package tv.cove.browser;

import android.annotation.TargetApi;
import android.graphics.*;
import android.os.*;
import android.view.*;
import android.widget.FrameLayout;

// The remote cursor, built like the system mouse pointer: a small picture in its own screen layer, moved by
// its own thread. A page or toolbar that keeps the main thread busy no longer holds it up.
// Android 8 and 9 cannot give an app such a layer, so there it stays an ordinary view.
final class Cursor implements Choreographer.FrameCallback,SurfaceHolder.Callback {
    interface Follower { void moved(float scrollX,float scrollY); }
    private static final long WAIT=300;
    /** How long a cursor stays after its last use. */
    static final long REST=3000;
    private final Follower follower;
    private final CursorPath path;
    private final int size;
    private final Handler main=new Handler(Looper.getMainLooper());
    private final View dot;
    private final Paint pen=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Runnable follow=this::follow,rest=this::rest,rested;
    private final Rect from,to=new Rect();
    private HandlerThread thread;
    private Handler clock=main;
    private SurfaceView host;
    private SurfaceControl layer;
    private Surface picture;
    private SurfaceControl.Transaction change;
    private boolean visible,clear=true,shown,ticking,asked,asleep=true,timing;
    private long askedAt,awakeUntil;

    Cursor(FrameLayout stage,float density,Follower follower,Runnable rested){
        this.follower=follower;this.rested=rested;path=new CursorPath(density);size=Math.round(19*density);from=new Rect(0,0,size,size);
        dot=new View(stage.getContext()){@Override protected void onDraw(Canvas c){paint(c);}};
        dot.setVisibility(View.INVISIBLE);stage.addView(dot,size,size);
        if(Build.VERSION.SDK_INT<29)return;
        thread=new HandlerThread("CoveCursor",android.os.Process.THREAD_PRIORITY_URGENT_DISPLAY);thread.start();
        clock=new Handler(thread.getLooper());
        // Holds the layer above the window. Nothing is drawn in it, so it takes no screen-sized memory.
        // It sits behind the page in the view order, so it never receives touches.
        host=new SurfaceView(stage.getContext());host.setZOrderOnTop(true);
        host.getHolder().setFormat(PixelFormat.TRANSLUCENT);host.getHolder().addCallback(this);
        stage.addView(host,0,new FrameLayout.LayoutParams(-1,-1));
    }
    private void paint(Canvas c){
        float r=size/2f;
        pen.setColor(0xb5000000);c.drawCircle(r,r,r,pen);
        pen.setColor(Color.WHITE);c.drawCircle(r,r,r*.78f,pen);
        pen.setColor(0xff7733dd);c.drawCircle(r,r,r*.47f,pen);
    }
    void bringToFront(){dot.bringToFront();}
    synchronized float getX(){return path.x;}
    synchronized float getY(){return path.y;}
    int getWidth(){return size;}
    int getHeight(){return size;}
    synchronized boolean visible(){return visible;}
    synchronized void setVisible(boolean value){visible=value;show();}
    synchronized void setClear(boolean value){clear=value;show();}
    synchronized boolean awake(){return !asleep;}
    /** Show the cursor and restart its hide timer. True when it was hidden. */
    synchronized boolean wake(){
        boolean was=asleep;
        asleep=false;awakeUntil=SystemClock.uptimeMillis()+REST;
        if(!timing){timing=true;clock.postDelayed(rest,REST);}
        if(was)show();
        return was;
    }
    synchronized void sleep(){asleep=true;show();}
    // Runs on the cursor's thread, so a busy page cannot keep the cursor on screen.
    private void rest(){
        synchronized(this){
            long now=SystemClock.uptimeMillis();
            if(path.moving())awakeUntil=now+REST;
            timing=awakeUntil>now;
            if(timing){clock.postDelayed(rest,awakeUntil-now);return;}
            asleep=true;show();
        }
        main.post(rested);
    }
    synchronized void bounds(int width,int height){path.bounds(width-size,height-size);show();}
    synchronized void place(float x,float y){path.place(x,y);show();}
    synchronized boolean moving(){return path.moving();}
    synchronized int direction(){return path.direction();}
    void press(int key,boolean scroll,boolean full){
        synchronized(this){wake();path.press(key,SystemClock.uptimeMillis(),scroll,full);show();tick();}
        report();
    }
    synchronized void tilt(float x,float y,float axis,boolean full){wake();path.tilt(x,y,axis,SystemClock.uptimeMillis(),full);tick();}
    synchronized void stop(long at){if(path.moving())wake();path.stop(at,SystemClock.uptimeMillis());show();}

    private void tick(){
        if(ticking)return;
        ticking=true;clock.post(()->Choreographer.getInstance().postFrameCallback(this));
    }
    @Override public void doFrame(long nanos){
        boolean onMain;
        synchronized(this){
            onMain=thread==null;
            if(onMain&&Looper.myLooper()!=Looper.getMainLooper())return;
            long now=nanos/1000000;
            path.frame(now,asked&&SystemClock.uptimeMillis()-askedAt>WAIT);
            show();
            ticking=path.busy();
            if(ticking)Choreographer.getInstance().postFrameCallback(this);
            if(!onMain&&!asked){asked=true;askedAt=SystemClock.uptimeMillis();main.post(follow);}
        }
        if(onMain)report();
    }
    private void follow(){synchronized(this){asked=false;}report();}
    // Main thread only: scrolling, the toolbar arrow and the playback strip follow the cursor.
    private void report(){
        float sx,sy;
        synchronized(this){sx=path.scrollX;sy=path.scrollY;path.scrollX=path.scrollY=0;}
        follower.moved(sx,sy);
    }
    private void show(){
        boolean on=visible&&!clear&&!asleep;
        if(thread==null){
            dot.setX(path.shownX());dot.setY(path.shownY());
            int state=on?View.VISIBLE:View.INVISIBLE;
            if(dot.getVisibility()!=state)dot.setVisibility(state);
            return;
        }
        if(layer!=null)place(on);
    }
    @TargetApi(29) private void place(boolean on){
        int left=Math.round(path.shownX()),top=Math.round(path.shownY());
        boolean moved=left!=to.left||top!=to.top;
        if(on==shown&&(!on||!moved))return;
        if(on){to.set(left,top,left+size,top+size);change.setGeometry(layer,from,to,Surface.ROTATION_0);}
        if(on!=shown){shown=on;change.setVisibility(layer,on);}
        change.apply();
    }
    @TargetApi(29) @Override public synchronized void surfaceCreated(SurfaceHolder holder){
        drop();
        if(thread==null)return;
        try{
            layer=new SurfaceControl.Builder().setName("CoveCursor").setParent(host.getSurfaceControl())
                .setBufferSize(size,size).setFormat(PixelFormat.TRANSLUCENT).build();
            picture=new Surface(layer);
            Canvas c=picture.lockCanvas(null);
            c.drawColor(0,PorterDuff.Mode.CLEAR);paint(c);picture.unlockCanvasAndPost(c);
            change=new SurfaceControl.Transaction();change.setLayer(layer,1);
            shown=false;to.setEmpty();
        }catch(RuntimeException e){
            // Keep a working cursor on a TV that refuses the layer.
            drop();close();
            if(!asleep)wake();
        }
        show();
    }
    @Override public void surfaceChanged(SurfaceHolder holder,int format,int width,int height){}
    @Override public synchronized void surfaceDestroyed(SurfaceHolder holder){drop();}
    @TargetApi(29) private void drop(){
        if(change!=null)change.close();
        if(picture!=null)picture.release();
        if(layer!=null)layer.release();
        change=null;picture=null;layer=null;shown=false;
    }
    synchronized void close(){
        path.stop(0,0);ticking=timing=false;clock.removeCallbacks(rest);
        if(thread!=null)thread.quitSafely();
        thread=null;clock=main;
    }
}
