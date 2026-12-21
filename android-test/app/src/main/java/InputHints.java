package tv.cove.home;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

final class InputHints {
    static String prefix(KeyEvent e) {
        int key=e.getKeyCode();
        if(e.isFromSource(InputDevice.SOURCE_MOUSE))return "inputDevice('mouse');";
        if(KeyEvent.isGamepadButton(key))return "inputDevice('pad');";
        InputDevice d=e.getDevice();
        // Android can combine DPAD, GAMEPAD and KEYBOARD bits on TV remotes.
        // Identify the sender of this press, independently of connected controllers.
        String name=d==null?"":d.getName().toLowerCase(java.util.Locale.ROOT);
        if(key==KeyEvent.KEYCODE_DPAD_CENTER||name.contains("remote")||name.contains("g10")
                ||name.contains("g20")||name.contains("google tv")||name.contains("android tv"))
            return "inputDevice('remote');";
        if(d!=null&&(name.contains("xbox")||name.contains("gamepad")||
                d.getMotionRange(MotionEvent.AXIS_X,InputDevice.SOURCE_JOYSTICK)!=null||
                d.getMotionRange(MotionEvent.AXIS_HAT_X,InputDevice.SOURCE_JOYSTICK)!=null))
            return "inputDevice('pad');";
        if(e.isFromSource(InputDevice.SOURCE_DPAD)||key==KeyEvent.KEYCODE_BACK)
            return "inputDevice('remote');";
        if(e.getSource()==InputDevice.SOURCE_GAMEPAD)return "inputDevice('pad');";
        if((d!=null&&d.getKeyboardType()==InputDevice.KEYBOARD_TYPE_ALPHABETIC)
                ||key==KeyEvent.KEYCODE_F2||key==KeyEvent.KEYCODE_ESCAPE||key==KeyEvent.KEYCODE_TAB
                ||key==KeyEvent.KEYCODE_SPACE||key==KeyEvent.KEYCODE_NUMPAD_ENTER)
            return "inputDevice('keyboard');";
        return "inputDevice('remote');";
    }
}
