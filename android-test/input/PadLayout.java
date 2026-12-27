package tv.cove.input;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

/** Gives every controller the same buttons and right stick, whichever driver the TV has for it. */
public final class PadLayout {
    private static final int SONY=0x054c;
    private static int keysOf=Integer.MIN_VALUE,axisOf=Integer.MIN_VALUE,axis;
    private static boolean shifted;
    private PadLayout(){}
    /** The button that was pressed, by its position on the controller. */
    public static int key(KeyEvent e){
        int k=e.getKeyCode();
        if(!KeyEvent.isGamepadButton(k))return k;
        if(e.getDeviceId()!=keysOf){keysOf=e.getDeviceId();shifted=raw(e.getDevice());}
        return shifted?sony(k):k;
    }
    /** The same event with that button, for views and system fallbacks further on. */
    public static KeyEvent event(KeyEvent e){
        int k=key(e);
        return k==e.getKeyCode()?e:as(e,k);
    }
    /** What a button does in a popup: the same event for other keys, null for buttons without a use there. */
    public static KeyEvent menu(KeyEvent e){
        if(!KeyEvent.isGamepadButton(e.getKeyCode()))return e;
        switch(key(e)){
            case KeyEvent.KEYCODE_BUTTON_A:return as(e,KeyEvent.KEYCODE_DPAD_CENTER);
            case KeyEvent.KEYCODE_BUTTON_B:return as(e,KeyEvent.KEYCODE_BACK);
            case KeyEvent.KEYCODE_BUTTON_L1:return as(e,KeyEvent.KEYCODE_PAGE_UP);
            case KeyEvent.KEYCODE_BUTTON_R1:return as(e,KeyEvent.KEYCODE_PAGE_DOWN);
            default:return null;
        }
    }
    private static KeyEvent as(KeyEvent e,int k){
        return new KeyEvent(e.getDownTime(),e.getEventTime(),e.getAction(),k,e.getRepeatCount(),e.getMetaState(),
            e.getDeviceId(),0,e.getFlags(),e.getSource());
    }
    // Without a driver, Android numbers PlayStation buttons in the order the controller sends them. Only then is there a C button.
    private static boolean raw(InputDevice d){
        return d!=null&&d.getVendorId()==SONY&&d.hasKeys(KeyEvent.KEYCODE_BUTTON_C)[0];
    }
    static int sony(int k){
        switch(k){
            case KeyEvent.KEYCODE_BUTTON_A:return KeyEvent.KEYCODE_BUTTON_X;
            case KeyEvent.KEYCODE_BUTTON_B:return KeyEvent.KEYCODE_BUTTON_A;
            case KeyEvent.KEYCODE_BUTTON_C:return KeyEvent.KEYCODE_BUTTON_B;
            case KeyEvent.KEYCODE_BUTTON_X:return KeyEvent.KEYCODE_BUTTON_Y;
            case KeyEvent.KEYCODE_BUTTON_Y:return KeyEvent.KEYCODE_BUTTON_L1;
            case KeyEvent.KEYCODE_BUTTON_Z:return KeyEvent.KEYCODE_BUTTON_R1;
            case KeyEvent.KEYCODE_BUTTON_L1:return KeyEvent.KEYCODE_BUTTON_L2;
            case KeyEvent.KEYCODE_BUTTON_R1:return KeyEvent.KEYCODE_BUTTON_R2;
            case KeyEvent.KEYCODE_BUTTON_L2:return KeyEvent.KEYCODE_BUTTON_SELECT;
            case KeyEvent.KEYCODE_BUTTON_R2:return KeyEvent.KEYCODE_BUTTON_START;
            case KeyEvent.KEYCODE_BUTTON_SELECT:return KeyEvent.KEYCODE_BUTTON_THUMBL;
            case KeyEvent.KEYCODE_BUTTON_START:return KeyEvent.KEYCODE_BUTTON_THUMBR;
            default:return k;
        }
    }
    /** The up and down axis of the right stick, or -1. The others of these four axes are triggers. */
    public static int scrollAxis(InputDevice d){
        if(d==null)return -1;
        if(d.getId()==axisOf)return axis;
        axisOf=d.getId();
        boolean ry=has(d,MotionEvent.AXIS_RY),rz=has(d,MotionEvent.AXIS_RZ);
        boolean named=has(d,MotionEvent.AXIS_LTRIGGER)||has(d,MotionEvent.AXIS_BRAKE);
        return axis=rz&&(!ry||named||raw(d))?MotionEvent.AXIS_RZ:ry?MotionEvent.AXIS_RY:-1;
    }
    private static boolean has(InputDevice d,int axis){return d.getMotionRange(axis,InputDevice.SOURCE_JOYSTICK)!=null;}
    /** Forget a device that was unplugged. Its number can be used again. */
    public static void forget(){keysOf=axisOf=Integer.MIN_VALUE;}
}
