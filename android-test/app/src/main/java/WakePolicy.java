package tv.cove.home;

// Called on the main thread. A fresh dream or screen-off invalidates a pending return.
final class WakePolicy {
    enum Event { START, STOP, OFF, ON, BOOT }
    private boolean dreaming,off;
    boolean dreaming(){return dreaming;}
    boolean schedule(Event event,boolean enabled){
        switch(event){
            case START: dreaming=true;return false;
            case OFF: off=true;return false;
            case ON: off=false;break;
            case STOP: dreaming=false;break;
            case BOOT: return !dreaming&&!off;
        }
        return enabled&&!dreaming&&!off;
    }
}
