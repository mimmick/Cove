package tv.cove.input;

import android.app.Dialog;
import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.widget.EditText;

/** Lets every device answer a popup the way it works in the rest of the app. */
public final class Popup {
    private Popup(){}
    private static int dp(Context a,int n){return Math.round(n*a.getResources().getDisplayMetrics().density);}
    private static GradientDrawable tile(Context a,int top,int bottom,int stroke){
        GradientDrawable d=new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,new int[]{top,bottom});
        d.setCornerRadius(dp(a,10));d.setStroke(Math.max(1,dp(a,1)),stroke);return d;
    }
    /** A small action menu, not a substitute for long searchable lists or text fields. */
    public static AlertDialog grid(Context a,String title,String[] labels,int selected,String back,
            DialogInterface.OnClickListener choose,DialogInterface.OnClickListener cancel){
        ScrollView scroll=new ScrollView(a);
        LinearLayout stack=new LinearLayout(a);stack.setOrientation(LinearLayout.VERTICAL);
        stack.setPadding(dp(a,16),dp(a,8),dp(a,16),dp(a,8));scroll.addView(stack);
        boolean player=a.getPackageName().equals("tv.cove.player");
        int focusColor=player?0xff092435:0xff260345;
        Button[] buttons=new Button[labels.length];
        AlertDialog.Builder builder=new AlertDialog.Builder(a).setTitle(title).setView(scroll);
        if(back!=null)builder.setNegativeButton(back,cancel);
        AlertDialog dialog=inputs(builder.create());
        for(int i=0;i<labels.length;i+=2){
            LinearLayout row=new LinearLayout(a);row.setOrientation(LinearLayout.HORIZONTAL);row.setGravity(Gravity.TOP);
            stack.addView(row,new LinearLayout.LayoutParams(-1,-2));
            for(int j=i;j<Math.min(i+2,labels.length);j++){
                final int index=j;
                Button b=new Button(a);buttons[j]=b;b.setId(View.generateViewId());b.setAllCaps(false);
                b.setText((j==selected?"✓  ":"")+labels[j]);b.setTextSize(16);b.setGravity(Gravity.START|Gravity.CENTER_VERTICAL);
                b.setMinHeight(dp(a,64));b.setMinimumWidth(0);b.setPadding(dp(a,14),dp(a,8),dp(a,14),dp(a,8));
                b.setStateListAnimator(null);b.setBackgroundTintList(null);
                int[] focused={android.R.attr.state_focused},plain={};
                StateListDrawable bg=new StateListDrawable();
                bg.addState(focused,tile(a,player?0xffd2fff8:Color.WHITE,player?0xff66ddda:0xffdeebff,Color.WHITE));
                bg.addState(new int[]{android.R.attr.state_hovered},tile(a,0xff58758c,0xff314057,0xffa5bdcf));
                bg.addState(plain,tile(a,0xff34465e,0xff222e42,0xff65758c));
                b.setBackground(bg);b.setTextColor(new ColorStateList(new int[][]{focused,plain},new int[]{focusColor,Color.WHITE}));
                LinearLayout.LayoutParams params=new LinearLayout.LayoutParams(0,-2,1);
                params.setMargins(dp(a,4),dp(a,4),dp(a,4),dp(a,4));row.addView(b,params);
                b.setOnClickListener(v->{dialog.dismiss();choose.onClick(dialog,index);});
            }
            if(i+1==labels.length){View spacer=new View(a);row.addView(spacer,new LinearLayout.LayoutParams(0,1,1));}
        }
        for(int i=0;i<buttons.length;i++){
            Button b=buttons[i];
            if(i%2==1)b.setNextFocusLeftId(buttons[i-1].getId());
            if(i%2==0&&i+1<buttons.length)b.setNextFocusRightId(buttons[i+1].getId());
            if(i>=2)b.setNextFocusUpId(buttons[i-2].getId());
            if(i+2<buttons.length)b.setNextFocusDownId(buttons[i+2].getId());
            else if(i%2==1&&i+1<buttons.length)b.setNextFocusDownId(buttons[i+1].getId());
        }
        dialog.show();
        if(dialog.getWindow()!=null){
            int width=Math.min(dp(a,720),(int)(a.getResources().getDisplayMetrics().widthPixels*.87f));
            dialog.getWindow().setLayout(width,-2);
        }
        if(buttons.length>0)buttons[Math.max(0,Math.min(selected,buttons.length-1))].requestFocus();
        return dialog;
    }
    public static <T extends Dialog> T inputs(T dialog){
        // Android's own controller fallback goes by the driver's button numbers, so without a
        // PlayStation driver ✕ would cancel. Send the button by its position instead.
        dialog.setOnKeyListener((d,code,e)->{
            if(dialog.getCurrentFocus() instanceof EditText && (e.isFromSource(InputDevice.SOURCE_GAMEPAD)||e.isFromSource(InputDevice.SOURCE_JOYSTICK))){
                int key=PadLayout.key(e);
                if(key==KeyEvent.KEYCODE_BUTTON_A||key==KeyEvent.KEYCODE_BUTTON_THUMBL){
                    if(e.getAction()==KeyEvent.ACTION_DOWN&&e.getRepeatCount()==0)ControllerKeys.open((EditText)dialog.getCurrentFocus());
                    return true;
                }
            }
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
