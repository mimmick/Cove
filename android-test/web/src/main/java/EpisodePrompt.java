package tv.cove.browser;

import android.app.Dialog;
import android.content.res.ColorStateList;
import android.graphics.*;
import android.graphics.drawable.*;
import android.text.InputFilter;
import android.view.*;
import android.view.inputmethod.*;
import android.widget.*;
import org.json.JSONObject;
import org.mozilla.geckoview.MediaSession;

// Every question about what is playing. Playback pauses while one is open and resumes when it closes.
final class EpisodePrompt {
    private interface Chosen { void at(int season,int episode); }
    private final BrowserActivity a;
    private Dialog dialog;
    private LinearLayout panel;
    private TextView detail;
    private EpisodeCountdown countdown;
    EpisodePrompt(BrowserActivity owner){a=owner;}
    boolean open(){return dialog!=null;}
    void close(){if(dialog!=null)dialog.dismiss();}

    // Says what set this question off, in the space between the question and its answers.
    private void why(EpisodeReason reason){
        if(reason==null)return;
        int tint=reason.level==EpisodeReason.MATCH?0xff94f7e2:reason.level==EpisodeReason.GUESS?0xffffd796:0xffc3c8ff;
        TextView line=new TextView(a);line.setText(reason.text);line.setTextSize(20);line.setTextColor(tint);
        line.setTypeface(Typeface.create("sans-serif-medium",Typeface.NORMAL));
        // A bar instead of a pane, so it does not look like something to press.
        GradientDrawable bar=new GradientDrawable();bar.setColor(tint);bar.setCornerRadius(a.dp(2));bar.setSize(a.dp(4),a.dp(26));
        line.setCompoundDrawablesWithIntrinsicBounds(bar,null,null,null);line.setCompoundDrawablePadding(a.dp(11));
        // The gap below the text now sits below this line.
        detail.setPadding(0,0,0,a.dp(10));
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-1,-2);lp.bottomMargin=a.dp(6);panel.addView(line,lp);
    }
    private String listed(){return "My List has S"+a.strip.s+" E"+a.strip.n+".";}
    /** Opens the panel, or replaces its contents with the next question. */
    private void show(String heading,String text){
        if(dialog==null)create();
        if(countdown!=null){countdown.stop();countdown=null;}
        panel.removeAllViews();
        TextView badge=new TextView(a);
        badge.setText("COVE   /   PLAYBACK PAUSED");badge.setLetterSpacing(.14f);
        badge.setTextSize(12);badge.setTextColor(0xff94f7e2);panel.addView(badge);
        TextView title=new TextView(a);
        title.setText(heading);title.setTypeface(Typeface.create("sans-serif-medium",Typeface.NORMAL));
        title.setTextSize(25);title.setTextColor(Color.WHITE);
        title.setPadding(0,a.dp(9),0,a.dp(6));panel.addView(title);
        detail=new TextView(a);detail.setText(text);detail.setTextSize(17);detail.setTextColor(0xffd3dfef);
        detail.setPadding(0,0,0,a.dp(14));panel.addView(detail);
    }
    private void create(){
        MediaSession media=a.activeMedia!=null&&a.activeMedia.isActive()?a.activeMedia:null;
        a.stopMotion();if(media!=null)media.pause();else a.videos.command("pause");
        dialog=new Dialog(a,android.R.style.Theme_Material_Dialog_NoActionBar){
            private void input(){if(countdown!=null&&countdown.counting())countdown.restart();}
            @Override public boolean dispatchKeyEvent(KeyEvent e){input();return super.dispatchKeyEvent(tv.cove.input.PadLayout.event(e));}
            @Override public boolean dispatchTouchEvent(MotionEvent e){input();return super.dispatchTouchEvent(e);}
            @Override public boolean dispatchGenericMotionEvent(MotionEvent e){if(!e.isFromSource(InputDevice.SOURCE_JOYSTICK))input();return super.dispatchGenericMotionEvent(e);}
        };
        Window window=dialog.getWindow();
        window.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));window.setDimAmount(.46f);
        panel=new LinearLayout(a);panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(a.dp(28),a.dp(23),a.dp(28),a.dp(24));
        // Let the focused button grow without being cut at the row edge.
        panel.setClipChildren(false);panel.setClipToPadding(false);
        GradientDrawable frost=a.pane(0xe637435f,0xf00d1429,0x8288e9ee);
        frost.setCornerRadius(a.dp(23));panel.setBackground(frost);
        ScrollView scroll=new ScrollView(a);scroll.addView(panel);dialog.setContentView(scroll);
        dialog.setOnDismissListener(d->{
            dialog=null;panel=null;detail=null;countdown=null;a.check.settle();
            if(!a.foreground||a.isFinishing()||a.isDestroyed())return;
            if(media==null)a.videos.command("play");
            else if(a.activeMedia==media&&media.isActive())media.play();
        });
        dialog.show();
        window.setLayout(Math.min(a.dp(520),(int)(a.getResources().getDisplayMetrics().widthPixels*.90f)),WindowManager.LayoutParams.WRAP_CONTENT);
    }
    private Button button(String label,Runnable action){
        Button b=a.episodeButton(panel,label);b.setOnClickListener(v->action.run());return b;
    }

    // The less common answers share one row and stay quieter than Yes and No.
    private void others(){
        LinearLayout row=new LinearLayout(a);row.setBaselineAligned(false);row.setClipChildren(false);
        LinearLayout.LayoutParams below=new LinearLayout.LayoutParams(-1,-2);below.topMargin=a.dp(12);panel.addView(row,below);
        quiet(row,"Choose another episode",this::choose);
        if(a.check.enabled)quiet(row,"Something else is playing",this::other);
    }
    private void quiet(LinearLayout row,String label,Runnable action){
        Button b=a.episodeButton(row,label);b.setOnClickListener(v->action.run());
        b.setTextSize(15);b.setMinHeight(a.dp(46));b.setMinimumHeight(a.dp(46));b.setPadding(a.dp(6),a.dp(6),a.dp(6),a.dp(6));
        int[] focus={android.R.attr.state_focused},hover={android.R.attr.state_hovered},plain={};
        StateListDrawable pane=new StateListDrawable();
        pane.addState(focus,a.pane(0xffd2fff8,0xee66ddda,0xffffffff));
        pane.addState(hover,a.pane(0x885699a7,0x88245779,0x8a9dfff7));
        pane.addState(plain,a.pane(0x265f829f,0x1a253355,0x2ecdeaff));
        b.setBackground(pane);
        b.setTextColor(new ColorStateList(new int[][]{focus,plain},new int[]{0xff092435,0xffb9c8da}));
        LinearLayout.LayoutParams half=(LinearLayout.LayoutParams)b.getLayoutParams();
        half.width=0;half.weight=1;half.topMargin=0;if(row.getChildCount()>1)half.leftMargin=a.dp(10);
    }

    /** Playback moved on. This is the only question that can answer itself. */
    void next(String code,EpisodeReason reason){
        show("Did the next episode start?",a.strip.s<1?a.shortcutName==null?"Playback moved on.":a.shortcutName:listed()+(code.isEmpty()?"":" This looks like "+code+"."));
        why(reason);
        LinearLayout row=new LinearLayout(a);row.setGravity(Gravity.CENTER_VERTICAL);
        row.setBaselineAligned(false);row.setClipChildren(false);
        panel.addView(row,new LinearLayout.LayoutParams(-1,-2));
        Button yes=a.episodeButton(row,"Yes, next episode");
        LinearLayout.LayoutParams wide=(LinearLayout.LayoutParams)yes.getLayoutParams();wide.width=0;wide.weight=1;
        // The row carries the gap. Centering would otherwise push the button towards No.
        ((LinearLayout.LayoutParams)row.getLayoutParams()).topMargin=wide.topMargin;wide.topMargin=0;
        EpisodeCountdown ring=countdown=new EpisodeCountdown(a,yes::performClick);
        LinearLayout.LayoutParams circle=new LinearLayout.LayoutParams(a.dp(44),a.dp(44));
        circle.leftMargin=a.dp(12);row.addView(ring,circle);
        yes.setOnClickListener(v->{a.nextEpisode();close();});
        button("No, same episode",()->{a.declined=true;close();});
        others();
        CheckBox auto=new CheckBox(a);
        auto.setText("Autoplay the next episode");auto.setTextSize(16);auto.setMinHeight(a.dp(48));
        auto.setPadding(a.dp(8),0,a.dp(12),0);auto.setFocusable(true);
        a.glass(auto);a.animateFocus(auto);
        auto.setButtonTintList(new ColorStateList(new int[][]{{android.R.attr.state_focused},{}},new int[]{0xff092435,0xff94f7e2}));
        auto.setChecked(a.getPreferences(0).getBoolean("autoNext",false));
        auto.setOnCheckedChangeListener((box,on)->{
            a.getPreferences(0).edit().putBoolean("autoNext",on).apply();
            if(on)ring.restart();else ring.stop();
        });
        LinearLayout.LayoutParams below=new LinearLayout.LayoutParams(-1,-2);below.topMargin=a.dp(12);panel.addView(auto,below);
        yes.requestFocus();
        if(auto.isChecked())ring.restart();
    }

    /** The page names a different episode of this show. */
    void match(int s,int n,String title,EpisodeReason reason){
        show("Are you watching S"+s+" E"+n+"?",a.shortcutName+(title.isEmpty()?"":"  ·  "+title)+"\n"+listed());
        why(reason);
        button("Yes, S"+s+" E"+n,()->save(s,n)).requestFocus();
        button("No, still S"+a.strip.s+" E"+a.strip.n,()->{a.check.quiet=true;close();});
        others();
    }
    /** Nothing on the page names this show. A row is given when the page names another My List title. */
    void still(int row,EpisodeReason reason){
        ShelfList shelf=row<0?null:a.check.shelf();
        show("Still watching "+a.shortcutName+"?",listed());
        why(reason);
        Button mine=null,theirs=null;
        if(shelf!=null)theirs=button("No, "+shelf.name(row),()->have(shelf,row));
        mine=button("Yes, "+a.shortcutName,()->{
            a.check.quiet=true;a.check.remember();
            if(a.check.placed())close();else pick(null);
        });
        button(shelf==null?"No, something else":"Something else",this::other);
        (theirs==null?mine:theirs).requestFocus();
    }
    /** This show is playing, but its episode was never chosen for this source. */
    void pick(EpisodeReason reason){
        pickers("Which episode of "+a.shortcutName+"?","Asked once for this source.",reason,a.strip.counts,a.strip.s,a.strip.n,this::save);
    }
    private void choose(){pickers("Which episode is playing?","",null,a.strip.counts,a.strip.s,a.strip.n,this::save);}
    private void save(int s,int n){
        a.chooseEpisode(s,n);a.check.place();close();
    }
    void other(){
        show("What are you watching?","Cove keeps "+a.shortcutName+" at S"+a.strip.s+" E"+a.strip.n+".");
        Button add=button("A new show to add",this::add);
        if(a.check.shelf().rows.length>0)button("A title already in My List",this::shelf);
        button("Don’t add it",()->{a.declined=true;a.check.ignored=true;close();});
        add.requestFocus();
    }
    private void shelf(){
        ShelfList shelf=a.check.shelf();
        show("Choose from My List","Cove will follow this title instead.");
        String[] names=new String[shelf.rows.length];
        for(int i=0;i<names.length;i++)names[i]=shelf.name(i)+(shelf.season(i)>0?"":"   ·   Movie");
        // A list keeps only the rows on screen, however long My List is.
        ListView list=new ListView(a);list.setDivider(null);
        list.setSelector(a.pane(0xffd2fff8,0xee66ddda,0xffffffff));list.setDrawSelectorOnTop(false);
        list.setAdapter(new ArrayAdapter<String>(a,android.R.layout.simple_list_item_1,names){
            @Override public View getView(int i,View old,ViewGroup parent){
                TextView v=(TextView)super.getView(i,old,parent);v.setTextSize(18);v.setSingleLine(true);
                v.setEllipsize(android.text.TextUtils.TruncateAt.END);
                v.setTextColor(new ColorStateList(new int[][]{{android.R.attr.state_selected},{}},new int[]{0xff092435,Color.WHITE}));
                return v;
            }
        });
        list.setOnItemClickListener((l,v,i,x)->have(shelf,i));
        panel.addView(list,new LinearLayout.LayoutParams(-1,a.dp(Math.min(5,names.length)*48)));
        list.requestFocus();
    }
    private void have(ShelfList shelf,int row){
        int s=shelf.season(row);
        if(s==0){a.watchInstead("have",shelf.id(row),shelf.name(row),"{}",0,0);close();return;}
        JSONObject counts;
        try{counts=new JSONObject(shelf.counts(row));}catch(Exception e){counts=new JSONObject();}
        pickers("Which episode of "+shelf.name(row)+"?","",null,counts,s,Math.max(1,shelf.episode(row)),(season,episode)->{
            a.watchInstead("have",shelf.id(row),shelf.name(row),shelf.counts(row),season,episode);close();
        });
    }
    private void add(){
        show("What is the show called?","Cove finds it when you go back to My List.");
        EditText entry=new EditText(a);entry.setSingleLine();
        entry.setImeOptions(EditorInfo.IME_ACTION_NEXT|EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        entry.setFilters(new InputFilter[]{new InputFilter.LengthFilter(100)});
        a.glass(entry);entry.setMinHeight(a.dp(50));entry.setHintTextColor(0xff66868d);
        entry.setHint("Show name");entry.setText(a.viewing.suggestion());entry.selectAll();
        panel.addView(entry,new LinearLayout.LayoutParams(-1,-2));
        Runnable go=()->{
            String name=Viewing.clean(entry.getText().toString());
            if(name.length()<2){entry.setError("Enter the show’s name");return;}
            InputMethodManager keys=a.getSystemService(InputMethodManager.class);
            if(keys!=null)keys.hideSoftInputFromWindow(entry.getWindowToken(),0);
            pickers("Which episode of "+name+"?","",null,new JSONObject(),1,1,(s,n)->{
                a.watchInstead("new","",name,"{}",s,n);close();
                a.message("Go back to Cove to add "+name);
            });
        };
        button("Next",go);
        entry.setOnClickListener(v->a.showKeyboard(entry));
        entry.setOnEditorActionListener((v,i,e)->{
            if(e!=null&&e.getAction()!=KeyEvent.ACTION_DOWN)return true;
            go.run();return true;
        });
        entry.requestFocus();entry.post(()->a.showKeyboard(entry));
    }
    // Up and down change the number, so OK has to lead on to the next field.
    private NumberPicker picker(Runnable next){
        NumberPicker p=new NumberPicker(a){
            private boolean pressed;
            @Override public boolean dispatchKeyEvent(KeyEvent e){
                int k=e.getKeyCode();
                if(k!=KeyEvent.KEYCODE_DPAD_CENTER&&k!=KeyEvent.KEYCODE_ENTER&&k!=KeyEvent.KEYCODE_NUMPAD_ENTER&&k!=KeyEvent.KEYCODE_SPACE&&k!=KeyEvent.KEYCODE_BUTTON_A)return super.dispatchKeyEvent(e);
                // The release of the key that opened this window is not a press here.
                if(e.getAction()==KeyEvent.ACTION_DOWN)pressed=true;
                else if(pressed){pressed=false;if(!e.isCanceled())next.run();}
                return true;
            }
        };
        p.setDescendantFocusability(ViewGroup.FOCUS_BLOCK_DESCENDANTS);
        StateListDrawable glow=new StateListDrawable();
        glow.addState(new int[]{android.R.attr.state_focused},a.pane(0x5566ddda,0x3366ddda,0xffd2fff8));
        p.setBackground(glow);return p;
    }
    private void pickers(String heading,String text,EpisodeReason reason,JSONObject counts,int s,int n,Chosen done){
        show(heading,text);
        detail.setText(text.isEmpty()?"Up and down to change, OK for the next field.":text+" Up and down to change, OK for the next field.");
        why(reason);
        LinearLayout fields=new LinearLayout(a);fields.setGravity(Gravity.CENTER);
        Button[] save={null};
        NumberPicker number=picker(()->save[0].requestFocus()),season=picker(()->number.requestFocus());
        int found=0;
        for(java.util.Iterator<String> i=counts.keys();i.hasNext();)try{found=Math.max(found,Integer.parseInt(i.next()));}catch(NumberFormatException ignored){}
        final int last=found;
        season.setMinValue(1);season.setMaxValue(last>0?last:999);season.setValue(Math.max(1,s));
        number.setMinValue(1);number.setMaxValue(Math.max(1,counts.optInt(""+season.getValue(),9999)));
        number.setValue(Math.max(1,n));
        season.setOnValueChangedListener((picker,old,value)->number.setMaxValue(Math.max(1,counts.optInt(""+value,9999))));
        for(NumberPicker picker:new NumberPicker[]{season,number}){
            LinearLayout column=new LinearLayout(a);column.setOrientation(LinearLayout.VERTICAL);
            TextView label=new TextView(a);label.setText(picker==season?"Season":"Episode");
            label.setGravity(Gravity.CENTER);label.setTextColor(0xffd3dfef);label.setTextSize(15);
            picker.setWrapSelectorWheel(false);picker.setContentDescription(label.getText());
            column.addView(label);column.addView(picker,a.dp(145),a.dp(142));fields.addView(column);
        }
        panel.addView(fields);
        save[0]=button("Save and resume",()->{
            int x=season.getValue(),y=number.getValue();
            if(last>0&&counts.optInt(""+x,0)<y){
                detail.setText("Choose an available season and episode");return;
            }
            done.at(x,y);
        });
        season.requestFocus();
    }
}
