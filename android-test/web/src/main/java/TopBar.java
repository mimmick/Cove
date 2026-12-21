package tv.cove.browser;

// The overlay never resizes the page. Mouse hover stays active while moving onto the arrow.
final class TopBar {
    static final long TIMEOUT=7000;
    private boolean open;
    boolean visible(){return open;}
    void show(boolean fullscreen){open=!fullscreen;}
    void hide(){open=false;}
    boolean arrow(boolean fullscreen,boolean pointing,float top){
        return !open&&!fullscreen&&pointing&&top<=0f;
    }
    enum Action { EXIT_VIDEO, OPEN, CLOSE }
    Action backAction(boolean full){return full?Action.EXIT_VIDEO:open?Action.CLOSE:Action.OPEN;}
    boolean hover(boolean full,float x,float y,float edge,boolean shown,float left,float width,float height){
        return !open&&!full&&y>=0&&(y<=edge||shown&&y<height&&x>=left&&x<left+width);
    }
    static float left(float pointerCenter,float pageWidth,float width){
        return Math.max(0,Math.min(pageWidth-width,pointerCenter-width*.5f));
    }
}
