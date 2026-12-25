package tv.cove.home;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

final class InputHints {
    private static final String[][] arrows=new String[5][4];
    static String press(String prefix,int key){
        if(key<19||key>22)return prefix+"press("+key+")";
        int i=prefix.equals("inputDevice('remote');")?0:prefix.equals("inputDevice('pad');")?1:
              prefix.equals("inputDevice('keyboard');")?2:prefix.equals("inputDevice('ps');")?4:3;
        if(arrows[i][key-19]==null)arrows[i][key-19]=prefix+"press("+key+")";
        return arrows[i][key-19];
    }
    /** PlayStation controllers get their own button symbols. */
    static String pad(InputDevice d){return d!=null&&d.getVendorId()==0x054c?"inputDevice('ps');":"inputDevice('pad');";}
    private static InputDevice previous;
    private static String normalized="";
    static String prefix(KeyEvent e) {
        int key=e.getKeyCode();
        if(e.isFromSource(InputDevice.SOURCE_MOUSE))return "inputDevice('mouse');";
        InputDevice d=e.getDevice();
        if(KeyEvent.isGamepadButton(key))return pad(d);
        // Android can combine DPAD, GAMEPAD and KEYBOARD bits on TV remotes.
        // Identify the sender of this press, independently of connected controllers.
        if(previous!=d){previous=d;normalized=d==null?"":d.getName().toLowerCase(java.util.Locale.ROOT);}
        String name=normalized;
        if(key==KeyEvent.KEYCODE_DPAD_CENTER||name.contains("remote")||name.contains("g10")
                ||name.contains("g20")||name.contains("google tv")||name.contains("android tv"))
            return "inputDevice('remote');";
        if(d!=null&&(name.contains("xbox")||name.contains("gamepad")||
                d.getMotionRange(MotionEvent.AXIS_X,InputDevice.SOURCE_JOYSTICK)!=null||
                d.getMotionRange(MotionEvent.AXIS_HAT_X,InputDevice.SOURCE_JOYSTICK)!=null))
            return pad(d);
        if(e.isFromSource(InputDevice.SOURCE_DPAD)||key==KeyEvent.KEYCODE_BACK)
            return "inputDevice('remote');";
        if(e.getSource()==InputDevice.SOURCE_GAMEPAD)return pad(d);
        if((d!=null&&d.getKeyboardType()==InputDevice.KEYBOARD_TYPE_ALPHABETIC)
                ||key==KeyEvent.KEYCODE_F2||key==KeyEvent.KEYCODE_ESCAPE||key==KeyEvent.KEYCODE_TAB
                ||key==KeyEvent.KEYCODE_SPACE||key==KeyEvent.KEYCODE_NUMPAD_ENTER)
            return "inputDevice('keyboard');";
        return "inputDevice('remote');";
    }
}
