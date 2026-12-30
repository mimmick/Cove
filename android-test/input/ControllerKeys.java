package tv.cove.input;

import android.app.AlertDialog;
import android.content.Context;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.content.res.ColorStateList;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

/** A local keyboard for the TV's own editable dialogs, independent of the installed IME. */
final class ControllerKeys {
    private static final String[][] PAGES={{"1234567890","qwertyuiop","asdfghjkl'","zxcvbnm,.?"},{"1234567890","!@#$%^&*()","-_=+[]{}\\|","~`:;\"<>/€£"}};
    private final EditText target;
    private final Context context;
    private final String original;
    private final int first,last;
    private final LinearLayout content,grid;
    private final TextView preview;
    private AlertDialog dialog;
    private int shift,page;
    private ControllerKeys(EditText target){
        this.target=target;context=target.getContext();original=target.getText().toString();
        first=target.getSelectionStart();last=target.getSelectionEnd();
        content=new LinearLayout(context);content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(12),dp(8),dp(12),dp(8));preview=new TextView(context);preview.setTextSize(20);
        content.addView(preview);grid=new LinearLayout(context);grid.setOrientation(LinearLayout.VERTICAL);content.addView(grid);
    }
    static void open(EditText t){new ControllerKeys(t).show();}
    private int dp(int n){return Math.round(n*context.getResources().getDisplayMetrics().density);}
    private void show(){
        InputMethodManager ime=(InputMethodManager)context.getSystemService(Context.INPUT_METHOD_SERVICE);
        if(ime!=null)ime.hideSoftInputFromWindow(target.getWindowToken(),0);
        dialog=Popup.inputs(new AlertDialog.Builder(context).setTitle("Keyboard").setView(content)
            .setNegativeButton("Cancel",(d,i)->restore()).setPositiveButton("Done",null).create());
        dialog.setOnCancelListener(d->restore());
        dialog.setOnKeyListener((d,k,e)->{
            int code=PadLayout.key(e);
            if(code==KeyEvent.KEYCODE_BUTTON_THUMBL||code==KeyEvent.KEYCODE_BUTTON_X||code==KeyEvent.KEYCODE_BUTTON_Y||code==KeyEvent.KEYCODE_BUTTON_START){
                if(e.getAction()==KeyEvent.ACTION_DOWN&&e.getRepeatCount()==0){
                    if(code==KeyEvent.KEYCODE_BUTTON_THUMBL)toggle();else if(code==KeyEvent.KEYCODE_BUTTON_X)erase();else if(code==KeyEvent.KEYCODE_BUTTON_Y)put(" ");else dialog.dismiss();
                }return true;
            }
            KeyEvent mapped=PadLayout.menu(e);if(mapped==e)return false;if(mapped!=null)dialog.dispatchKeyEvent(mapped);return true;
        });
        draw();dialog.show();
        dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_HIDDEN);
        dialog.getWindow().setLayout(Math.min(dp(900),(int)(context.getResources().getDisplayMetrics().widthPixels*.96f)),-2);
        ((LinearLayout)grid.getChildAt(1)).getChildAt(0).requestFocus();
    }
    private void restore(){target.setText(original);target.setSelection(Math.max(0,Math.min(first,original.length())),Math.max(0,Math.min(last,original.length())));}
    private void update(){boolean secret=target.getTransformationMethod() instanceof android.text.method.PasswordTransformationMethod;preview.setText(secret?new String(new char[target.length()]).replace('\0','•'):target.getText());}
    private void put(String s){int a=Math.max(0,target.getSelectionStart()),b=Math.max(0,target.getSelectionEnd());target.getText().replace(Math.min(a,b),Math.max(a,b),s);update();}
    private void erase(){int a=Math.max(0,target.getSelectionStart()),b=Math.max(0,target.getSelectionEnd());if(a==b&&a>0)a=Character.offsetByCodePoints(target.getText(),a,-1);target.getText().delete(Math.min(a,b),Math.max(a,b));update();}
    private void toggle(){shift=(shift+1)%3;draw();}
    private Button button(LinearLayout row,String label,Runnable act){
        Button b=new Button(context);b.setAllCaps(false);b.setText(label);b.setTextSize(16);b.setMinWidth(0);b.setMinimumWidth(0);b.setPadding(0,0,0,0);b.setStateListAnimator(null);b.setBackgroundTintList(null);
        StateListDrawable bg=new StateListDrawable();int[] focus={android.R.attr.state_focused};
        for(int color:new int[]{0xffeef4ff,0xff28354b}){GradientDrawable shape=new GradientDrawable();shape.setColor(color);shape.setCornerRadius(dp(6));bg.addState(color==0xffeef4ff?focus:new int[]{},shape);}
        b.setBackground(bg);b.setTextColor(new ColorStateList(new int[][]{focus,new int[]{}},new int[]{0xff121e33,Color.WHITE}));
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(0,dp(42),1);lp.setMargins(dp(3),dp(3),dp(3),dp(3));row.addView(b,lp);b.setOnClickListener(v->act.run());return b;
    }
    private LinearLayout row(){LinearLayout r=new LinearLayout(context);grid.addView(r,new LinearLayout.LayoutParams(-1,-2));return r;}
    private void draw(){
        grid.removeAllViews();
        for(String chars:PAGES[page]){
            LinearLayout r=row();for(int n=0;n<chars.length();n++){String c=chars.substring(n,n+1),shown=shift>0&&page==0?c.toUpperCase(java.util.Locale.ROOT):c;
                button(r,shown,()->{put(shown);if(shift==1&&page==0){shift=0;draw();}});}
        }
        LinearLayout r=row();button(r,shift==2?"⇪ Caps":"⇧ Shift",this::toggle);button(r,page==0?"#+=":"abc",()->{page=1-page;draw();});button(r,"Space",()->put(" "));button(r,"⌫ Delete",this::erase);button(r,"Done",()->dialog.dismiss());
        update();if(dialog!=null&&dialog.isShowing())((LinearLayout)grid.getChildAt(1)).getChildAt(0).requestFocus();
    }
}
