package tv.cove.input;

import android.app.Dialog;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.widget.EditText;

/** Lets every device answer a popup the way it works in the rest of the app. */
public final class Popup {
    private Popup(){}
    public static <T extends Dialog> T inputs(T dialog){
        // Android's own controller fallback goes by the driver's button numbers, so without a
        // PlayStation driver ✕ would cancel. Send the button by its position instead.
        dialog.setOnKeyListener((d,code,e)->{
            KeyEvent menu=PadLayout.menu(e);
            // After a mouse or finger nothing has the focus, and Android's fallback for A is what brings it back.
            if(menu==e||code==KeyEvent.KEYCODE_BUTTON_A&&PadLayout.key(e)==code&&dialog.getWindow().getDecorView().isInTouchMode())return false;
            if(menu!=null)dialog.dispatchKeyEvent(menu);
            return true;
        });
        // A right-click goes back, except in a text field, where it opens the paste menu.
        dialog.getWindow().getDecorView().setOnGenericMotionListener((v,e)->{
            if(e.getActionMasked()!=MotionEvent.ACTION_BUTTON_PRESS||e.getActionButton()!=MotionEvent.BUTTON_SECONDARY
                ||!e.isFromSource(InputDevice.SOURCE_MOUSE)||dialog.getCurrentFocus() instanceof EditText)return false;
            dialog.onBackPressed();return true;
        });
        return dialog;
    }
}
