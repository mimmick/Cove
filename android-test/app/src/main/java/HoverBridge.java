package tv.cove.home;

import android.view.MotionEvent;
import android.view.View;
import android.webkit.WebView;

// Some TV WebViews omit DOM mousemove. Keep platform click and scroll handling.
final class HoverBridge implements View.OnHoverListener {
    private final WebView web;
    private float x,y,lastX=Float.NaN,lastY;
    private boolean inFlight,pending,resting;
    HoverBridge(WebView web){this.web=web;}
    @Override public boolean onHover(View v,MotionEvent e){
        if(e.getActionMasked()==MotionEvent.ACTION_HOVER_EXIT){
            cancel();
        }else if(e.getButtonState()==0&&v.getWidth()>0&&v.getHeight()>0){
            if(e.getX()==lastX&&e.getY()==lastY)return false;
            // A mouse shaken by the table must not take the focus from a remote or controller in use.
            float slack=5*v.getResources().getDisplayMetrics().density;
            if(resting&&Math.abs(e.getX()-lastX)<slack&&Math.abs(e.getY()-lastY)<slack)return false;
            resting=false;
            lastX=e.getX();lastY=e.getY();
            x=e.getX()/v.getWidth();
            y=e.getY()/v.getHeight();
            pending=true;dispatchLatest();
        }
        return false;
    }
    void cancel(){pending=false;}
    /** Another device is in use. Wait for the mouse to really move. */
    void rest(){pending=false;resting=true;}
    // Send immediately. While WebView is busy, keep just the newest position.
    private void dispatchLatest(){
        if(inFlight||!pending)return;
        pending=false;
        if(!web.isShown()||!web.hasWindowFocus())return;
        inFlight=true;
        web.evaluateJavascript("window.coveHover&&window.coveHover("+x+","+y+")",ignored->{
            inFlight=false;
            if(pending)dispatchLatest();
        });
    }
}
