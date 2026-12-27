package tv.cove.browser;

import android.view.View;
import org.json.JSONObject;

/** The web engine behind the page. Everything the person touches lives outside it, so both versions of the app work the same. */
abstract class Engine {
    /** The media a page is playing, for the play and skip buttons. */
    interface Media {
        boolean isActive();
        void play();void pause();
        void seekForward();void seekBackward();
        void nextTrack();void previousTrack();
    }
    /** An open line to one of the scripts in a page. */
    interface Line {
        void send(JSONObject message);
        void close();
    }
    /** One end of such lines in the app. */
    interface Listener {
        void opened(Line line,String url);
        void heard(Line line,JSONObject message);
        void closed(Line line);
    }
    final BrowserActivity a;
    Engine(BrowserActivity owner){a=owner;}
    /** Creates the page view. */
    abstract View view();
    /** Prepares ad blocking, then calls startHome. */
    abstract void start();
    abstract void load(String url);
    abstract void reload();
    abstract void back();
    abstract void forward();
    abstract void exitFullScreen();
    /** Scrolls whatever is under this point, in screen pixels. */
    abstract void scroll(float x,float y,float atX,float atY);
    abstract void click(float x,float y);
    /** A finger is on the page. */
    void finger(){}
    abstract void active(boolean on);
    abstract void close();
    /** The ad blocker's menu. */
    abstract void options();
    abstract String cacheLabel();
    abstract void clearCache(String host);
    /** What to show in the address field for a page of the engine's own, or null. */
    String ownPage(String url){return null;}
}
