package tv.cove.browser;

import tv.cove.input.Popup;
import android.app.*;
import android.content.*;
import android.graphics.Color;
import android.os.*;
import android.view.*;
import android.widget.*;
import org.json.JSONObject;

final class MediaStrip {
    final BrowserActivity a;
    final LinearLayout row;
    final Button episode;
    boolean editing,manual,edge;
    int s,n,draftS,draftN;
    JSONObject counts=new JSONObject();
    final Runnable hide=()->{if(editing)setEdge(true);else setEdge(false);};
    private String lastTitle="";
    private boolean lastEdit;
    private int lastSeason,lastNumber;
    MediaStrip(BrowserActivity activity,FrameLayout root,TextView clock){
        a=activity;
        row=new LinearLayout(a);row.setGravity(Gravity.CENTER);row.setVisibility(View.GONE);
        row.setBackground(a.pane(0xe52a4058,0xec0b162b,0x557bdfe1));
        int pad=a.dp(5);row.setPadding(pad,pad,pad,pad);
        row.addView(clock,new LinearLayout.LayoutParams(-2,-2));
        episode=chip("S1 E1","Edit current season and episode",this::edit);
        root.addView(row,new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.CENTER_HORIZONTAL));
        s=a.getIntent().getIntExtra("coveSeason",0);n=a.getIntent().getIntExtra("coveEpisode",0);
        try{counts=new JSONObject(a.getIntent().getStringExtra("coveCounts"));}catch(Exception ignored){}
    }
    Button chip(String text,String label,Runnable action){
        Button b=new Button(a);b.setText(text);b.setAllCaps(false);b.setTextSize(15);b.setSingleLine(true);
        b.setFocusable(false);a.glass(b);a.animateFocus(b);
        b.setContentDescription(label);b.setOnClickListener(v->{action.run();});
        b.setOnHoverListener((v,e)->{if(e.getActionMasked()!=MotionEvent.ACTION_HOVER_EXIT){a.armBar();if(edge)setEdge(true);}return false;});
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-2,a.dp(44));lp.leftMargin=a.dp(5);row.addView(b,lp);return b;
    }
    void setEdge(boolean show){
        row.removeCallbacks(hide);
        if(show)row.postDelayed(hide,3500);
        if(edge!=show){edge=show;a.paintStatus();}
    }
    void paint(boolean visible,String detected){
        row.setVisibility(visible?View.VISIBLE:View.GONE);
        row.setTranslationY(a.bar.visible()?a.toolbar.getBottom()+a.dp(4):a.dp(6));
        if(!visible){highlight(null);editing=false;lastTitle="";return;}
        if(!a.linkedEpisode()&&!manual&&!editing&&detected.matches("S[0-9]+ E[0-9]+")){
            String[] code=detected.substring(1).split(" E");s=Integer.parseInt(code[0]);n=Integer.parseInt(code[1]);
        }
        update();
    }
    void update(){
        if(!lastTitle.isEmpty()&&lastEdit==editing&&lastSeason==(editing?draftS:s)&&lastNumber==(editing?draftN:n))return;
        lastEdit=editing;lastSeason=editing?draftS:s;lastNumber=editing?draftN:n;
        String title="S"+(editing?draftS:Math.max(1,s))+" E"+(editing?draftN:Math.max(1,n));
        lastTitle=title;episode.setText(editing?"Edit "+title:s>0&&n>0?title:"Set episode");
        episode.setContentDescription("Edit season and episode, "+episode.getText());
        episode.setTextColor(editing?0xff073728:episode.hasFocus()?0xff092435:Color.WHITE);
        if(!editing)a.glass(episode);
        else episode.setBackground(a.pane(0xffadffe1,0xff4ed59a,Color.WHITE));
    }
    void edit(){
        if(!editing){
            draftS=Math.max(1,s);draftN=Math.max(1,n);editing=true;
            if(a.mouse||a.touched){
                View[] save={null};
                NumberPicker number=new NumberField(a,()->save[0].requestFocus()),season=new NumberField(a,()->number.requestFocus());
                LinearLayout selectors=new LinearLayout(a);selectors.setGravity(Gravity.CENTER);
                season.setMinValue(1);season.setMaxValue(999);season.setValue(draftS);
                number.setMinValue(1);number.setMaxValue(Math.max(1,counts.optInt(""+draftS,9999)));number.setValue(draftN);
                season.setOnValueChangedListener((v,old,value)->{draftS=value;number.setMaxValue(Math.max(1,counts.optInt(""+value,9999)));});
                for(NumberPicker picker:new NumberPicker[]{season,number}){
                    picker.setContentDescription(picker==season?"Season":"Episode");
                    selectors.addView(picker,a.dp(120),a.dp(170));
                }
                AlertDialog box=Popup.inputs(new AlertDialog.Builder(a).setTitle("Season   /   Episode").setView(selectors)
                    .setPositiveButton("Save",(d,i)->{selectors.clearFocus();draftS=season.getValue();draftN=number.getValue();
                        if(counts.length()>0&&counts.optInt(""+draftS,0)<draftN){editing=false;update();a.message("Unknown season or episode");return;}
                        editing=true;edit();}).setNegativeButton("Cancel",null)
                    .setOnDismissListener(d->{editing=false;update();}).show());save[0]=box.getButton(AlertDialog.BUTTON_POSITIVE);season.requestFocus();return;
            }
            a.message("Up/down • Episode     Left/right • Season     OK • Save     Back • Cancel");
        }else{
            s=draftS;n=draftN;manual=true;editing=false;a.manualChanged();
            a.message((a.getIntent().hasExtra("coveVisit")?"Tracking ":"Session only • ")+"S"+s+" E"+n);
        }
        update();
    }
    void adjust(int k){
        if(k==21||k==22){
            int dir=k==22?1:-1,next=draftS+dir;
            while(counts.length()>0&&next>0&&next<=999&&counts.optInt(""+next,0)<=0)next+=dir;
            if(next>=1&&next<=999)draftS=next;
        }else draftN+=k==19?1:-1;
        draftN=Math.max(1,Math.min(draftN,Math.min(9999,counts.optInt(""+draftS,9999))));
        update();
    }
    Button hot;
    void highlight(Button target){
        if(hot==target)return;
        if(hot!=null)hot.setHovered(false);
        hot=target;
        if(hot!=null)hot.setHovered(true);
    }
    Button aim(){
        Button target=null;
        Cursor cursor=a.pointer;
        if(row.isShown()&&!a.mouse&&a.pointer.awake()&&!a.scrollMode&&cursor.visible()
                &&a.arrow.getVisibility()!=View.VISIBLE&&!a.bar.visible()){
            float x=cursor.getX()+cursor.getWidth()*.5f-row.getX();
            float y=cursor.getY()+cursor.getHeight()*.5f-row.getY();
            for(int i=1;i<row.getChildCount();i++){
                View v=row.getChildAt(i);
                if(v.isShown()&&x>=v.getLeft()&&x<v.getRight()&&y>=v.getTop()&&y<v.getBottom()){
                    target=(Button)v;break;
                }
            }
        }
        highlight(target);
        return target;
    }
    boolean key(int k,boolean down,int repeats){
        if(!editing||!row.isShown())return false;
        boolean ok=k==23||k==66||k==96||k==160,back=k==4||k==111;
        if(!ok&&!back&&(k<19||k>22))return false;
        if(!down)return true;
        if(edge)setEdge(true);
        if(back){editing=false;update();}
        else if(ok){if(repeats==0)edit();}
        else adjust(k);
        return true;
    }
}
