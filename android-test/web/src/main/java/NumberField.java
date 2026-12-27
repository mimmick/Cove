package tv.cove.browser;

import android.content.Context;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.widget.EditText;
import android.widget.NumberPicker;

/** A season or episode number for every device: arrows, number keys, the wheel, or a drag. OK leads on to the next field. */
final class NumberField extends NumberPicker {
    private final Runnable next;
    private OnValueChangeListener changed;
    private boolean pressed;
    private int typed;
    private long typedAt;
    NumberField(Context context,Runnable next){super(context);this.next=next;setWrapSelectorWheel(false);}
    @Override public void setOnValueChangedListener(OnValueChangeListener listener){changed=listener;super.setOnValueChangedListener(listener);}
    private void put(int value){
        int old=getValue();value=Math.max(getMinValue(),Math.min(getMaxValue(),value));
        if(value==old)return;
        setValue(value);if(changed!=null)changed.onValueChange(this,old,value);
    }
    private static int digit(int k){
        return k>=KeyEvent.KEYCODE_0&&k<=KeyEvent.KEYCODE_9?k-KeyEvent.KEYCODE_0:
            k>=KeyEvent.KEYCODE_NUMPAD_0&&k<=KeyEvent.KEYCODE_NUMPAD_9?k-KeyEvent.KEYCODE_NUMPAD_0:-1;
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e){
        // The number itself is open as a text field.
        if(findFocus() instanceof EditText)return super.dispatchKeyEvent(e);
        int k=e.getKeyCode(),digit=digit(k);
        boolean down=e.getAction()==KeyEvent.ACTION_DOWN;
        if(digit>=0){
            if(down&&e.getRepeatCount()==0){
                long now=SystemClock.uptimeMillis();
                typed=now-typedAt<1500&&typed*10+digit<=getMaxValue()?typed*10+digit:digit;typedAt=now;
                if(typed>0)put(typed);
            }
            return true;
        }
        if(k!=KeyEvent.KEYCODE_DPAD_CENTER&&k!=KeyEvent.KEYCODE_ENTER&&k!=KeyEvent.KEYCODE_NUMPAD_ENTER&&k!=KeyEvent.KEYCODE_SPACE)return super.dispatchKeyEvent(e);
        // The release of the key that opened this window is not a press here.
        if(down)pressed=true;
        else if(pressed){pressed=false;if(!e.isCanceled())next.run();}
        return true;
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e){
        if(e.getActionMasked()!=MotionEvent.ACTION_SCROLL)return super.dispatchGenericMotionEvent(e);
        float turn=e.getAxisValue(MotionEvent.AXIS_VSCROLL);
        if(turn!=0)put(getValue()+(turn<0?1:-1));
        return true;
    }
}
