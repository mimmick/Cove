package tv.cove.home;

import android.view.MotionEvent;
import android.view.View;
import android.webkit.WebView;

// Some TV WebViews omit DOM mousemove. Keep platform click and scroll handling.
final class HoverBridge implements View.OnHoverListener {
    private final WebView web;
    private float x,y,lastX=Float.NaN,lastY;
    private boolean inFlight,pending;
    HoverBridge(WebView web){this.web=web;}
    @Override public boolean onHover(View v,MotionEvent e){
        if(e.getActionMasked()==MotionEvent.ACTION_HOVER_EXIT){
            cancel();
        }else if(e.getButtonState()==0&&v.getWidth()>0&&v.getHeight()>0){
            if(e.getX()==lastX&&e.getY()==lastY)return false;
            lastX=e.getX();lastY=e.getY();
            x=e.getX()/v.getWidth();
            y=e.getY()/v.getHeight();
            pending=true;dispatchLatest();
        }
        return false;
    }
    void cancel(){pending=false;}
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
