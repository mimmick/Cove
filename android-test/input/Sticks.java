package tv.cove.input;

import java.util.Arrays;

/** What each controller's sticks and D-pad last said. A resting controller never speaks for the one in use. */
public final class Sticks {
    /** One controller. */
    public static final class Pad {
        public final int device;
        /** The arrow its D-pad holds, the arrow its stick gives in menus, or 0. */
        public int hat,arrow;
        /** Its stick is off centre. */
        public boolean tilted;
        /** Android was last told that it is off centre, and turns that into arrows until told otherwise. */
        public boolean passed;
        private boolean centred;
        Pad(int device){this.device=device;}
        /** A trigger sent on a stick's axis rests at one end. Trust the axis once it has been near the middle. */
        public float scroll(float value){
            if(Math.abs(value)<.2f)centred=true;
            return centred?value:0;
        }
    }
    private Pad[] pads=new Pad[4];
    private int count;
    public Pad of(int device){
        for(int i=0;i<count;i++)if(pads[i].device==device)return pads[i];
        if(count==pads.length)pads=Arrays.copyOf(pads,count*2);
        return pads[count++]=new Pad(device);
    }
    public void forget(int device){
        for(int i=0;i<count;i++)if(pads[i].device==device){pads[i]=pads[--count];pads[count]=null;return;}
    }
    public void clear(){Arrays.fill(pads,null);count=0;}
    /** The arrow a D-pad reported as two axes is holding. The one already held wins on a diagonal. */
    public static int hat(float x,float y,int held){
        int across=x<-.5f?21:x>.5f?22:0,along=y<-.5f?19:y>.5f?20:0;
        return held!=0&&(held==across||held==along)?held:across!=0?across:along;
    }
}
