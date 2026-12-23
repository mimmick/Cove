package tv.cove.browser;

import android.content.Context;
import android.graphics.*;
import android.os.SystemClock;
import android.view.View;

/** A small ring that fills for ten seconds after a three second wait, then accepts the next episode. */
final class EpisodeCountdown extends View {
    static final long WAIT=3000,LENGTH=10000;
    private final Paint pen=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF box=new RectF();
    private final Runnable done;
    private long start;
    private final Runnable tick=this::advance;
    EpisodeCountdown(Context context,Runnable done){
        super(context);this.done=done;
        pen.setStrokeCap(Paint.Cap.ROUND);pen.setTextAlign(Paint.Align.CENTER);
        // Takes no room until autoplay is on, so Yes is as wide as the other buttons.
        setVisibility(GONE);setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    }
    /** Also called on input, so the ring never finishes while someone is choosing. */
    void restart(){
        stop();start=SystemClock.uptimeMillis()+WAIT;
        postDelayed(tick,WAIT);
    }
    void stop(){removeCallbacks(tick);start=0;setVisibility(INVISIBLE);}
    void off(){stop();setVisibility(GONE);}
    boolean counting(){return start!=0;}
    private void advance(){
        if(start==0)return;
        // Another window is in front. Wait again when this one returns.
        if(!hasWindowFocus()){restart();return;}
        if(SystemClock.uptimeMillis()-start>=LENGTH){stop();done.run();return;}
        setVisibility(VISIBLE);invalidate();
        // Ten small redraws a second look smooth at this size and leave the TV free.
        postDelayed(tick,100);
    }
    @Override protected void onDetachedFromWindow(){stop();super.onDetachedFromWindow();}
    @Override protected void onDraw(Canvas canvas){
        float size=Math.min(getWidth(),getHeight()),line=size*.1f;
        float part=Math.max(0,Math.min(1,(SystemClock.uptimeMillis()-start)/(float)LENGTH));
        box.set(line,line,size-line,size-line);
        pen.setStyle(Paint.Style.STROKE);pen.setStrokeWidth(line);
        pen.setColor(0x40ffffff);canvas.drawOval(box,pen);
        pen.setColor(0xff94f7e2);canvas.drawArc(box,-90,360*part,false,pen);
        pen.setStyle(Paint.Style.FILL);pen.setColor(Color.WHITE);pen.setTextSize(size*.38f);
        canvas.drawText(String.valueOf((int)Math.ceil((1-part)*LENGTH/1000)),size/2,size/2-(pen.ascent()+pen.descent())/2,pen);
    }
}
