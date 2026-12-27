package tv.cove.browser;

import tv.cove.input.Popup;
import android.app.*;
import android.graphics.*;
import android.graphics.drawable.*;
import android.hardware.input.InputManager;
import android.content.res.ColorStateList;
import android.os.*;
import android.text.*;
import android.view.*;
import android.view.inputmethod.*;
import android.widget.*;
import java.util.List;
import tv.cove.input.*;
import org.mozilla.geckoview.*;

public final class BrowserActivity extends Activity {
    static final String ID="uBlock0@raymondhill.net";
    static final String XPI="https://addons.mozilla.org/firefox/downloads/file/5316374/ublock_origin-1.77.4.xpi";
    static final String HOME="https://fmhy.net/";
    boolean centered;
    float density;
    GeckoView page;
    GeckoSession session;
    WebExtensionController extensions;
    WebExtension blocker;
    GeckoRuntime runtime;
    boolean playing,foreground,mouseIdle=true;
    FrameLayout surface;
    // The mouse and the remote cursor each hide on their own timer. Using one never wakes or hides the other.
    final Runnable mouseTimer=this::hideMouse;
    void keepAwake(){page.setKeepScreenOn(foreground&&playing&&full);}
    private void hideMouse(){
        mouseIdle=true;
        if(mouse)arrow.setVisibility(View.INVISIBLE);
        surface.setPointerIcon(PointerIcon.getSystemIcon(this,PointerIcon.TYPE_NULL));
    }
    // The remote cursor has already hidden itself. Put away what followed it.
    private void rested(){
        if(pointer.awake())return;
        if(strip!=null)strip.highlight(null);
        if(!mouse)arrow.setVisibility(View.INVISIBLE);
        pointer.setClear(scrollMode);
    }
    void hideCursors(){
        surface.removeCallbacks(mouseTimer);
        pointer.sleep();rested();hideMouse();
    }
    void activity(boolean physical){
        touched=false;
        if(!physical){
            boolean woke=pointer.wake();
            if(!woke&&!mouse)return;
            mouse=false;arrow.setVisibility(View.INVISIBLE);pointer.setClear(scrollMode);
            if(!scrollMode)updateArrow(pointer.getX(),pointer.getY());
            return;
        }
        if(strip!=null)strip.highlight(null);
        if(!mouse){mouse=true;scrollMode=false;arrow.setVisibility(View.INVISIBLE);pointer.setClear(false);}
        if(mouseIdle){mouseIdle=false;surface.setPointerIcon(PointerIcon.getSystemIcon(this,PointerIcon.TYPE_ARROW));}
        surface.removeCallbacks(mouseTimer);
        if(foreground)surface.postDelayed(mouseTimer,Cursor.REST);
    }
    SiteTools menu;
    PlayerUpdater updates;
    Button address,shield;
    private EpisodeChange episodeChange=new EpisodeChange();
    MediaSession activeMedia;
    private int confirmedSteps;
    boolean declined;
    final EpisodeCheck check=new EpisodeCheck(this);
    final EpisodePrompt prompt=new EpisodePrompt(this);
    /** A question may only interrupt real playback in front of the person. */
    boolean canAsk(){
        return (activeMedia!=null&&activeMedia.isActive()||videos.live())&&foreground&&playing&&hasWindowFocus()&&sourceId==null
            &&!prompt.open()&&!strip.editing&&!check.ignored&&(clock.duration==0||clock.duration>=120);
    }
    private final Runnable askEpisode=()->{
        if(!canAsk())return;
        String code=episodeChange.take(this.viewing.watched());
        if(code==null)return;
        String now="S"+this.strip.s+" E"+this.strip.n;
        if(check.enabled&&!code.isEmpty()&&!EpisodeChange.next(now,code)){
            // A jump, not the following episode. Say which one it is.
            if(code.equals(now))return;
            int split=code.indexOf(" E"),s=Integer.parseInt(code.substring(1,split)),n=Integer.parseInt(code.substring(split+2));
            prompt.match(s,n,check.title(s,n),check.why(code));
        }else prompt.next(code,code.isEmpty()?EpisodeReason.began(episodeChange.cause):check.why(code));
    };
    void nextEpisode(){
        confirmedSteps++;declined=false;
        if(strip.manual||linkedEpisode()){
            strip.manual=true;
            if(strip.n>=strip.counts.optInt(""+strip.s,9999)){strip.s++;strip.n=1;}else strip.n++;
            confirmedSteps=0;strip.update();
        }
    }
    void chooseEpisode(int s,int n){
        strip.s=s;strip.n=n;strip.manual=true;strip.editing=false;
        confirmedSteps=0;declined=false;strip.update();paintStatus();
    }
    /** Track another title for the rest of this visit. My List gets the answer when the browser closes. */
    void watchInstead(String kind,String id,String name,String counts,int s,int n){
        check.replace(kind,id,name);
        try{strip.counts=new org.json.JSONObject(counts);}catch(org.json.JSONException e){strip.counts=new org.json.JSONObject();}
        chooseEpisode(s,n);
    }
    Button episodeButton(LinearLayout panel,String label){
        Button b=new Button(this);
        b.setText(label);b.setTextSize(18);b.setAllCaps(false);b.setSingleLine(false);
        b.setMinHeight(dp(54));b.setFocusable(true);glass(b);animateFocus(b);
        b.setPadding(dp(14),dp(10),dp(14),dp(10));
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-1,-2);
        lp.topMargin=dp(10);panel.addView(b,lp);return b;
    }
    boolean linkedEpisode(){return episodeChange.linked;}
    private void checkEpisode(){
        if(sourceId!=null)return;
        noteProgress();
        String code=check.enabled?check.code():WatchLabel.episode("",viewing.media,viewing.page,viewing.file,viewing.album);
        if(!check.enabled&&linkedEpisode()&&code.equals("Episode uncertain"))code=WatchLabel.episode(WatchLabel.episode("",viewing.page),viewing.media);
        episodeChange.title(code,
            viewing.media+"|"+viewing.page,viewing.watched());
        toolbar.removeCallbacks(askEpisode);
        toolbar.postDelayed(askEpisode,650);
        check.changed();
    }
    private TextView status;
    private final Runnable refreshStatus=this::paintStatus;
    MediaStrip strip;
    final PlaybackClock clock=new PlaybackClock();
    final VideoReports videos=new VideoReports(this);
    private long position(){
        return clock.known()?clock.position(SystemClock.elapsedRealtime()):viewing.watched();
    }
    private void noteProgress(){
        if(!clock.known())return;
        double seconds=position()/1000d;
        viewing.progress(seconds,clock.duration);
        episodeChange.reached(seconds,clock.duration,viewing.watched());
    }
    private boolean played;
    private String lateKey(int s,int n){return shortcut+"|"+s+"|"+n;}
    private String openedKey(){return lateKey(getIntent().getIntExtra("coveSeason",0),getIntent().getIntExtra("coveEpisode",0));}
    // One entry: remember whether the open My List episode was left near its end.
    private void saveLate(){
        if(visit==null||!episodeChange.linked||!clock.known()||!check.kind.isEmpty())return;
        android.content.SharedPreferences p=getPreferences(0);
        boolean late=episodeChange.late()&&confirmedSteps==0;
        if(late)p.edit().putString("late",lateKey(strip.s,strip.n)).apply();
        else if(openedKey().equals(p.getString("late",null)))p.edit().remove("late").apply();
    }
    private void playState(boolean value){
        playing=value;played|=value;keepAwake();
        if(value&&foreground)viewing.play();else viewing.pause();
    }
    private void playPosition(double seconds,double length,double rate,boolean run){
        noteProgress();
        clock.set(seconds,length,rate,run,SystemClock.elapsedRealtime());
        viewing.progress(seconds,length);
        long before=episodeChange.restarted;
        episodeChange.position(seconds,length,viewing.watched());
        if(before<0&&episodeChange.restarted>=0)checkEpisode();
    }
    void videoReport(double seconds,double length,double rate,boolean play,boolean run){
        boolean started=play&&!playing;
        playPosition(seconds,length,rate,run);
        if(play!=playing)playState(play);
        if(started)checkEpisode();
        paintStatus();
    }
    void videoGone(){
        noteProgress();clock.run(false,SystemClock.elapsedRealtime());
        playState(false);paintStatus();
    }
    void manualChanged(){confirmedSteps=0;declined=false;episodeChange=new EpisodeChange();if(visit!=null)episodeChange.start(strip.s,strip.n);paintStatus();}
    void paintStatus(){
        if(status==null||strip==null)return;
        status.removeCallbacks(refreshStatus);
        long now=position();
        boolean visible=foreground&&(bar.visible()||strip.edge)&&sourceId==null&&(playing||now>0||strip.s>0);
        if(!visible){strip.paint(false,"");return;}
        status.setText((playing?"Playing":"Paused")+"  "+WatchLabel.clock(now));
        status.setTextColor(playing?0xff91f4da:0xffe1ebfa);
        strip.paint(true,WatchLabel.episode("",viewing.media,viewing.page,viewing.file,viewing.album));
        if(playing)status.postDelayed(refreshStatus,Math.max(50,1000-now%1000));
    }
    LinearLayout toolbar;
    TextView welcome;
    Cursor pointer;
    View arrow;
    final TopBar bar=new TopBar();
    private long barDue;
    final Runnable timeout=new Runnable(){
        public void run(){
            long remaining=barDue-SystemClock.uptimeMillis();
            if(remaining>0){toolbar.postDelayed(this,remaining);return;}
            barDue=0;
            if(bar.visible()&&hasWindowFocus()){if(strip.editing)armBar();else closeBar();}
        }
    };
    private void cancelBarTimer(){
        if(barDue!=0){toolbar.removeCallbacks(timeout);barDue=0;}
    }
    // Every button remembers which device pressed it, so one person's release never ends another's press.
    private final Presses captured=new Presses(),arrows=new Presses(),oks=new Presses();
    private final Sticks sticks=new Sticks();
    // The device moving the cursor, or NOBODY.
    private static final int NOBODY=Integer.MIN_VALUE;
    private int mover=NOBODY;
    // A finger was used last.
    boolean touched;
    // Where the mouse was when it was last in use.
    private float restX=-1000,restY=-1000;
    private final InputManager.InputDeviceListener devices=new InputManager.InputDeviceListener(){
        public void onInputDeviceAdded(int id){PadLayout.forget();}
        public void onInputDeviceChanged(int id){PadLayout.forget();}
        // A controller that loses power never sends its releases.
        public void onInputDeviceRemoved(int id){
            PadLayout.forget();sticks.forget(id);captured.forget(id);
            if(oks.forget(id)&&oks.isEmpty())cancelHold();
            arrows.forget(id);if(mover==id)release(SystemClock.uptimeMillis());
        }
    };
    boolean fastSearch;
    boolean playerReady,extensionReady;
    String url="";
    Viewing viewing=new Viewing();
    boolean back,full,busy,active;
    int dp(float n){return Math.round(density*n);}
    boolean mouse;
    GradientDrawable pane(int top,int bottom,int border){
        GradientDrawable g=new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,new int[]{top,bottom});
        g.setCornerRadius(dp(10));g.setStroke(Math.max(1,dp(1)),border);return g;
    }
    void glass(TextView v){
        StateListDrawable bg=new StateListDrawable();
        int[] focus={android.R.attr.state_focused},hover={android.R.attr.state_hovered},plain={};
        bg.addState(focus,pane(0xffd2fff8,0xee66ddda,0xffffffff));
        bg.addState(hover,pane(0xb65699a7,0xbd245779,0xd49dfff7));
        bg.addState(plain,pane(0x605f829f,0x34253355,0x58cdeaff));
        v.setBackgroundTintList(null);
        v.setBackground(new RippleDrawable(ColorStateList.valueOf(0x55ffffff),bg,null));
        v.setTextColor(new ColorStateList(new int[][]{focus,plain},new int[]{0xff092435,Color.WHITE}));
        v.setPadding(dp(10),0,dp(10),0);
    }
    ImageButton home;
    void animateFocus(View v){
        v.setOnFocusChangeListener((view,focused)->{
            float scale=focused?1.045f:1f;
            view.animate().scaleX(scale).scaleY(scale).setDuration(115).start();
        });
    }
    GradientDrawable iconPane(boolean round,int top,int bottom,int edge){
        GradientDrawable d=pane(top,bottom,edge);
        if(round)d.setShape(GradientDrawable.OVAL);
        return d;
    }
    ImageButton icon(int res,String label,boolean round,Runnable action){
        ImageButton v=new ImageButton(this);
        v.setImageResource(res);v.setContentDescription(label);v.setStateListAnimator(null);
        v.setScaleType(ImageView.ScaleType.CENTER);v.setPadding(0,0,0,0);
        v.setFocusable(true);v.setOnClickListener(x->action.run());
        int[] focus={android.R.attr.state_focused},plain={};
        StateListDrawable bg=new StateListDrawable();
        bg.addState(focus,iconPane(round,0xffd2fff8,0xff66ddda,Color.WHITE));
        bg.addState(new int[]{android.R.attr.state_hovered},iconPane(round,0xb65699a7,0xbd245779,0xd49dfff7));
        bg.addState(plain,iconPane(round,round?0x70496a86:0x605f829f,round?0x80131b35:0x34253355,round?0x77deefff:0x58cdeaff));
        v.setBackgroundTintList(null);v.setBackground(new RippleDrawable(ColorStateList.valueOf(0x55ffffff),bg,null));
        boolean power=res==R.drawable.nav_power;
        v.setImageTintList(new ColorStateList(new int[][]{focus,plain},new int[]{power?0xffa20c28:0xff092435,power?0xffff6878:Color.WHITE}));
        LinearLayout.LayoutParams params=new LinearLayout.LayoutParams(dp(46),dp(46));
        params.setMargins(dp(3),0,dp(3),0);toolbar.addView(v,params);animateFocus(v);return v;
    }
    Button button(String text,int weight,Runnable action){
        Button b=new Button(this);
        b.setAllCaps(false);b.setText(text);b.setTextSize(15);
        b.setMinWidth(dp(54));b.setMinimumWidth(dp(54));b.setPadding(dp(13),0,dp(13),0);
        b.setStateListAnimator(null);
        b.setSingleLine();b.setEllipsize(TextUtils.TruncateAt.END);
        b.setTextDirection(View.TEXT_DIRECTION_LTR);
        b.setOnClickListener(v->action.run());
        glass(b);if(weight==0)animateFocus(b);
        LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(weight==0?-2:0,dp(46),weight);
        p.setMargins(dp(3),0,dp(3),0);toolbar.addView(b,p);return b;
    }
    @Override public void onCreate(Bundle state){
        super.onCreate(state);
        // Gecko loads on its own threads. Start it before building the toolbar.
        runtime=GeckoRuntime.getDefault(getApplicationContext());
        if(state!=null&&state.containsKey("launchMode"))setIntent((android.content.Intent)state.getParcelable("launchMode"));
        sourceMode(getIntent());
        shortcut=shortcutUrl(getIntent());
        visit=shortcut==null?null:getIntent().getStringExtra("coveVisit");
        if(visit!=null&&!visit.matches("[a-f0-9-]{36}"))visit=null;
        elapsed=getIntent().getLongExtra("coveElapsed",0);
        if(shortcut!=null){
            String label=getIntent().getStringExtra("label");
            shortcutName=label==null||label.trim().isEmpty()?android.net.Uri.parse(shortcut).getHost():label.trim();
        }
        density=getResources().getDisplayMetrics().density;
        fastSearch=getPreferences(0).getBoolean("liteSearch",true);
        FrameLayout stage=surface=new FrameLayout(this){
            @Override public PointerIcon onResolvePointerIcon(MotionEvent e,int index){
                if(mouseIdle)return PointerIcon.getSystemIcon(getContext(),PointerIcon.TYPE_NULL);
                return super.onResolvePointerIcon(e,index);
            }
        };
        stage.setBackgroundColor(0xff101e32);
        toolbar=new LinearLayout(this);toolbar.setPadding(dp(12),dp(8),dp(12),dp(8));
        toolbar.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
            new int[]{0xf0253952,0xe4091629}));
        toolbar.setClickable(true);
        toolbar.setVisibility(View.INVISIBLE);
        toolbar.setLayoutDirection(View.LAYOUT_DIRECTION_LTR);
        icon(R.drawable.nav_back,"Previous page",true,()->{
            if(back){stopMotion();session.goBack();centered=false;browse();}
            else message("No previous page");
        });
        home=icon(R.drawable.nav_home,shortcut==null?"Home":"Return to "+shortcutName,true,()->{if(sourceStart!=null)open(sourceStart);else open(shortcut==null?HOME:shortcut);});
        if(shortcut==null)home.setOnLongClickListener(v->{
            boolean blank=getPreferences(0).getBoolean("blank",false);
            Popup.inputs(new AlertDialog.Builder(this).setTitle("Open on startup")
                .setSingleChoiceItems(new String[]{"FMHY","Local start page"},blank?1:0,(d,i)->{
                    getPreferences(0).edit().putBoolean("blank",i==1).apply();d.dismiss();
                }).show());return true;
        });
        icon(R.drawable.nav_reload,"Reload",true,()->{if(active){session.reload();browse();}});
        address=button(shortcut==null?"Search or enter a website":shortcutName,1,this::edit);
        address.setGravity(Gravity.START|Gravity.CENTER_VERTICAL);
        if(shortcut!=null){
            address.setOnClickListener(null);address.setClickable(false);address.setFocusable(false);
            address.setContentDescription(shortcutName);
        }
        shield=button("uBlock · Checking",0,this::options);
        updates=new PlayerUpdater(this);
        if(shortcut==null){
            button("Updates",0,updates::check).setContentDescription("Check for browser updates");
            if(sourceId!=null)sourceButton();else icon(R.drawable.nav_tile,"Add tile to Home",false,this::pin);
        }
        icon(R.drawable.nav_site,"Site options",false,()->menu.open());
        icon(R.drawable.nav_power,"Exit browser",false,this::finish);
        page=new GeckoView(this);stage.addView(page,-1,-1);
        welcome=new TextView(this);welcome.setGravity(Gravity.CENTER);
        welcome.setBackgroundColor(0xff101e32);welcome.setTextColor(0xffefe8ff);
        welcome.setTextSize(19);welcome.setText("Cove Player Browser\n\nPress OK to search or enter a website.\nMove to the top edge and press OK on the arrow for the toolbar.\nHold an arrow at the edge to scroll.");
        stage.addView(welcome,-1,-1);
        getSystemService(InputManager.class).registerInputDeviceListener(devices,null);
        pointer=new Cursor(stage,density,this::moved,this::rested);
        menu=new SiteTools(this);
        arrow=new View(this){
            final Paint pen=new Paint(Paint.ANTI_ALIAS_FLAG);
            protected void onDraw(Canvas c){
                float center=getWidth()/2f;
                pen.setStyle(Paint.Style.FILL);pen.setColor(0xf5101e32);
                c.drawRoundRect(0,-dp(14),getWidth(),getHeight(),dp(14),dp(14),pen);
                pen.setColor(0xff95fff0);pen.setStyle(Paint.Style.STROKE);
                pen.setStrokeWidth(dp(3));pen.setStrokeCap(Paint.Cap.ROUND);
                c.drawLine(center-dp(8),dp(9),center,dp(16),pen);
                c.drawLine(center,dp(16),center+dp(8),dp(9),pen);
            }
        };
        arrow.setContentDescription("Open search and toolbar");
        arrow.setVisibility(View.INVISIBLE);arrow.setOnClickListener(v->controls());
        arrow.setFocusable(false);
        stage.addView(arrow,dp(54),dp(26));
        stage.addView(toolbar,new FrameLayout.LayoutParams(-1,-2,Gravity.TOP));
        status=new TextView(this);status.setTextSize(15);status.setSingleLine(true);
        status.setPadding(dp(12),0,dp(8),0);
        strip=new MediaStrip(this,stage,status);
        if(visit!=null){
            episodeChange.start(strip.s,strip.n);check.start();
            if(openedKey().equals(getPreferences(0).getString("late",null)))episodeChange.resumedLate();
        }
        pointer.bringToFront();
        strip.row.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->strip.aim());
        toolbar.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->paintStatus());
        setContentView(stage);
        if(Build.VERSION.SDK_INT>=33)getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
            android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,this::onBackPressed);
        stage.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->{
            pointer.bounds(page.getWidth(),page.getHeight());
            if(pointer.visible())moved(0,0);
        });
        // D-pad clicks are single taps. Avoid delaying them for double-tap zoom.
        runtime.getSettings().setDoubleTapZoomingEnabled(false);
        session=new GeckoSession(new GeckoSessionSettings.Builder().suspendMediaWhenInactive(true).build());
        session.setMediaSessionDelegate(new MediaSession.Delegate(){
            // Page video reports are more exact and take priority while they last.
            void state(boolean value){
                if(videos.live())return;
                noteProgress();clock.run(value,SystemClock.elapsedRealtime());playState(value);paintStatus();
            }
            public void onMetadata(GeckoSession s,MediaSession m,MediaSession.Metadata meta){noteProgress();viewing.metadata(meta.title,meta.album);checkEpisode();paintStatus();}
            public void onPositionState(GeckoSession s,MediaSession m,MediaSession.PositionState pos){
                if(videos.live()||videos.seen&&pos.duration<90||!(pos.position>=0)||Double.isInfinite(pos.position))return;
                playPosition(pos.position,pos.duration,pos.playbackRate,playing);paintStatus();
            }
            public void onPlay(GeckoSession s,MediaSession m){activeMedia=m;state(true);checkEpisode();}
            public void onPause(GeckoSession s,MediaSession m){state(false);}
            public void onStop(GeckoSession s,MediaSession m){
                if(videos.live())return;
                state(false);viewing.stop();if(!videos.seen)clock.clear();
            }
            public void onDeactivated(GeckoSession s,MediaSession m){state(false);}
        });
        session.setNavigationDelegate(new GeckoSession.NavigationDelegate(){
            public void onLocationChange(GeckoSession s,String uri,List<GeckoSession.PermissionDelegate.ContentPermission> perms,Boolean gesture){
                noteProgress();
                if(!url.equals(uri))episodeChange.moved();
                if(episodeChange.nearEnd>=0){episodeChange.changed=true;checkEpisode();}
                if(url.equals(uri))return;
                url=uri==null?"":uri;
                viewing.location(url);checkEpisode();
                if(bar.visible())refreshAddress();
            }
            public void onCanGoBack(GeckoSession s,boolean allowed){back=allowed;}
            public void onCanGoForward(GeckoSession s,boolean allowed){forward=allowed;}
            public GeckoResult<AllowOrDeny> onLoadRequest(GeckoSession s,LoadRequest r){
                if(r.target==TARGET_WINDOW_NEW){
                    if(r.hasUserGesture && Address.web(r.uri))page.post(()->s.loadUri(r.uri));
                    return GeckoResult.fromValue(AllowOrDeny.DENY);
                }
                return null;
            }
        });
        session.setContentDelegate(new GeckoSession.ContentDelegate(){
            public void onTitleChange(GeckoSession s,String title){viewing.page=Viewing.clean(title);checkEpisode();}
            public void onFullScreen(GeckoSession s,boolean enabled){
                stopMotion();menu.cancel();
                full=enabled;hideOverlay();
                if(enabled){
                    page.requestFocus();pointer.setVisible(true);
                    getWindow().getDecorView().setSystemUiVisibility(5894);
                    hideCursors();
                }else{
                    getWindow().getDecorView().setSystemUiVisibility(0);
                    page.post(()->{if(!full&&active)browse();});
                }
                keepAwake();
            }
            public void onCrash(GeckoSession s){message("Page stopped. Reopen Cove Browser.");finish();}
        });
        session.setProgressDelegate(new GeckoSession.ProgressDelegate(){
            public void onPageStop(GeckoSession s,boolean ok){if(!ok&&active)message("Page could not load. Check the address or connection.");}
        });
        session.open(runtime);page.setSession(session);
        extensions=runtime.getWebExtensionController();
        extensions.setPromptDelegate(new WebExtensionController.PromptDelegate(){
            public GeckoResult<WebExtension.PermissionPromptResponse> onInstallPromptRequest(WebExtension e,String[] permissions,String[] origins,String[] data){
                return GeckoResult.fromValue(new WebExtension.PermissionPromptResponse(busy&&ID.equals(e.id),false,false));
            }
        });
        extensions.setExtensionProcessDelegate(new WebExtensionController.ExtensionProcessDelegate(){
            public void onDisabledProcessSpawning(){failed();}
        });
        busy=true;
        // Both checks run locally and independently. Hold the homepage until both finish.
        loadExtensions();
        extensions.ensureBuiltIn("resource://android/assets/player/","player@cove.browser").accept(ext->{
            if(isDestroyed()||isFinishing())return;
            session.getWebExtensionController().setMessageDelegate(ext,menu,"coveplayer");
            session.getWebExtensionController().setMessageDelegate(ext,videos,"covemedia");
            playerReady=true;startupReady();
        },error->{message("Lite feeds unavailable.");playerReady=true;startupReady();});
    }
    void loadExtensions(){
        if(isDestroyed()||isFinishing())return;
        extensions.list().accept(list->{
            if(isFinishing()||isDestroyed())return;
            WebExtension found=null;
            for(WebExtension e:list)if(ID.equals(e.id)){found=e;break;}
            status(found);extensionReady=true;startupReady();
        },err->failed());
    }
    String sourceId,sourceStart;
    void sourceMode(android.content.Intent intent){
        sourceId=sourceTarget(intent);
        String start=sourceId==null?null:intent.getStringExtra("startUrl");
        sourceStart=start!=null&&start.length()<=4096&&Address.web(start)?start:null;
    }
    static String sourceTarget(android.content.Intent intent){
        if(intent==null||!"tv.cove.PICK_SOURCE".equals(intent.getAction()))return null;
        String id=intent.getStringExtra("titleId");
        return id!=null&&id.matches("tt[0-9]{5,12}")?id:null;
    }
    void sourceButton(){
        Button save=button("Set Source",0,()->saveSource(url));
        save.setTypeface(Typeface.DEFAULT_BOLD);save.setMinWidth(dp(124));save.setMinimumWidth(dp(124));
        save.setContentDescription("Set current page as My List source");
        StateListDrawable bg=new StateListDrawable();
        bg.addState(new int[]{android.R.attr.state_focused},pane(0xffa1ffce,0xff55e795,Color.WHITE));
        bg.addState(new int[]{android.R.attr.state_hovered},pane(0xff61edab,0xff30cf84,Color.WHITE));
        bg.addState(new int[]{},pane(0xff4ee693,0xff22c87c,0xff81ffbf));
        save.setBackground(new RippleDrawable(ColorStateList.valueOf(0x66ffffff),bg,null));
        save.setTextColor(0xff032c20);
    }
    void saveSource(String link){
        if(!Address.web(link)||link.length()>4096){message("Open a valid web page first.");return;}
        android.content.Intent i=new android.content.Intent("tv.cove.SET_SOURCE")
            .setClassName("tv.cove.launcher","tv.cove.home.SourceActivity").putExtra("url",link);
        if(sourceId!=null)i.putExtra("titleId",sourceId);
        try{
            if(getPackageManager().checkSignatures(getPackageName(),"tv.cove.launcher")!=android.content.pm.PackageManager.SIGNATURE_MATCH)
                throw new IllegalStateException();
            startActivityForResult(i,6125);
        }catch(RuntimeException unavailable){message("Update Cove TV to 0.9.1 to set a source.");}
    }
    String shortcut,shortcutName;
    String shortcutUrl(android.content.Intent intent){
        if(intent==null||!"tv.cove.OPEN".equals(intent.getAction()))return null;
        String value=intent.getStringExtra("url");

        return Address.web(value)&&value.length()<=4096?value:null;
    }
    @Override protected void onSaveInstanceState(Bundle state){
        super.onSaveInstanceState(state);
        android.content.Intent mode=new android.content.Intent(shortcut==null?android.content.Intent.ACTION_MAIN:"tv.cove.OPEN");
        if(shortcut!=null)mode.putExtra("url",shortcut).putExtra("label",shortcutName);
        if(sourceId!=null)mode.setAction("tv.cove.PICK_SOURCE").putExtra("titleId",sourceId).putExtra("startUrl",sourceStart);
        mode.putExtra("coveSeason",getIntent().getIntExtra("coveSeason",0)).putExtra("coveEpisode",getIntent().getIntExtra("coveEpisode",0));
        mode.putExtra("coveCounts",getIntent().getStringExtra("coveCounts"));
        for(String k:new String[]{"coveNames","coveShelf","coveOriginal"})mode.putExtra(k,getIntent().getStringExtra(k));
        mode.putExtra("covePlaced",check.placed());
        if(visit!=null)mode.putExtra("coveVisit",visit).putExtra("coveElapsed",elapsed);
        state.putParcelable("launchMode",mode);
    }
    @Override protected void onNewIntent(android.content.Intent intent){
        super.onNewIntent(intent);
        if(sourceId==null&&!declined&&!strip.manual&&!check.quiet)viewing.report(this);viewing=new Viewing();episodeChange=new EpisodeChange();
        String value=shortcutUrl(intent);
        String target=sourceTarget(intent);
        if(value==null&&target==null&&!android.content.Intent.ACTION_MAIN.equals(intent.getAction()))return;
        if(value==null&&shortcut==null&&sourceId==null&&target==null)return;
        reportVisit();declined=false;confirmedSteps=0;
        visit=intent.getStringExtra("coveVisit");elapsed=0;
        sourceMode(intent);
        setIntent(intent);shortcut=value;shortcutName=value==null?null:intent.getStringExtra("label");
        // A fresh GeckoSession separates history while retaining the shared browser profile.
        recreate();
    }
    void pin(){
        final String link=url;
        if(!Address.web(link)||link.length()>4096){message("Open a website with a shorter web address first.");return;}
        EditText name=new EditText(this);name.setSingleLine();name.setText(android.net.Uri.parse(link).getHost().replaceFirst("^www[.]",""));
        name.setFilters(new InputFilter[]{new InputFilter.LengthFilter(40)});name.selectAll();
        LinearLayout panel=new LinearLayout(this);panel.setOrientation(LinearLayout.VERTICAL);panel.setPadding(dp(22),dp(10),dp(22),0);
        TextView note=new TextView(this);note.setText("Choose a name for Home and Media. Hold OK on the saved tile to change its pattern.");
        panel.addView(note);panel.addView(name);
        Popup.inputs(new AlertDialog.Builder(this).setTitle("Add website to Cove").setView(panel)
            .setNegativeButton("Cancel",null).setPositiveButton("Add tile",(dialog,which)->{
                String label=name.getText().toString().trim();
                if(label.isEmpty())label=android.net.Uri.parse(link).getHost();
                android.content.Intent i=new android.content.Intent("tv.cove.PIN").setClassName("tv.cove.launcher","tv.cove.home.PinActivity").putExtra("url",link).putExtra("label",label);
                try{startActivityForResult(i,6124);}catch(RuntimeException ex){message("Update Cove TV to 0.7.0 to save websites.");}
            }).show());
    }
    void startupReady(){
        if(!playerReady||!extensionReady||isFinishing()||isDestroyed()||active)return;
        if(blocker==null&&!getPreferences(0).getBoolean("asked",false))options();
        else if(blocker==null||blocker.metaData.enabled)startHome();
    }
    void startHome(){
        if(sourceId!=null||shortcut!=null||!getPreferences(0).getBoolean("blank",false))
            page.post(()->{if(!active&&!isFinishing()&&!isDestroyed()&&hasWindowFocus()){String destination=sourceStart!=null?sourceStart:shortcut;open(destination==null?HOME:destination);}
                else if(!active&&!isFinishing()&&!isDestroyed())pendingStart=true;});
    }
    boolean pendingStart;
    @Override public void onWindowFocusChanged(boolean focus){
        super.onWindowFocusChanged(focus);
        if(!focus){cancelHold();stopMotion();sticks.clear();captured.clear();cancelBarTimer();}
        else if(bar.visible())armBar();
        else if(pendingStart){pendingStart=false;if(!active)startHome();}
    }
    void status(WebExtension e){
        busy=false;blocker=e;
        shield.setText(e==null?"uBlock · Install":e.metaData.enabled?"uBlock · On":"uBlock · Off");
    }
    void failed(){
        busy=false;shield.setText("uBlock · Check");
        message("Could not verify uBlock Origin. Protection is not confirmed.");
    }
    void message(String text){Toast.makeText(this,text,Toast.LENGTH_LONG).show();}
    void options(){
        if(busy){message("Checking uBlock Origin…");return;}
        if(blocker!=null){
            Popup.inputs(new AlertDialog.Builder(this).setTitle("uBlock Origin "+blocker.metaData.version)
              .setItems(new String[]{"Open dashboard","Check for extension updates",blocker.metaData.enabled?"Disable blocking":"Enable blocking","Close"},(d,i)->{
                  if(i==0){
                      if(blocker.metaData.enabled && blocker.metaData.baseUrl.startsWith("moz-extension:"))open(blocker.metaData.baseUrl+"dashboard.html");
                      else message("Enable uBlock Origin first.");
                  }
                  if(i==2){
                      busy=true;
                      int who=WebExtensionController.EnableSource.USER;
                      (blocker.metaData.enabled?extensions.disable(blocker,who):extensions.enable(blocker,who))
                        .accept(e->{status(e);if(active&&Address.web(url))session.reload();},err->{status(blocker);message("Could not change protection");});
                  }
                  if(i==1){
                      busy=true;shield.setText("Updating…");
                      extensions.update(blocker).accept(e->{status(e==null?blocker:e);message(e==null?"Already up to date":"uBlock Origin updated");},err->{status(blocker);message("Update failed");});
                  }
              }).show());return;
        }
        getPreferences(0).edit().putBoolean("asked",true).apply();
        Popup.inputs(new AlertDialog.Builder(this).setTitle("Install uBlock Origin?")
          .setMessage("Download Raymond Hill’s signed extension from Mozilla (about 6 MB). It can read and change data on all sites, see tabs and navigation, block requests, change privacy settings and store filter lists. Lists update periodically. Applies only to Cove Browser.")
          .setNegativeButton("Not now",(d,i)->startHome()).setPositiveButton("Install",(d,i)->{
              busy=true;shield.setText("Installing…");
              extensions.install(XPI).accept(e->{
                  if(e==null||!ID.equals(e.id)){failed();return;}
                  status(e);if(active)session.reload();else if(e.metaData.enabled)startHome();
              },err->{status(null);message("Install failed. Select uBlock to retry.");});
          }).show());
    }
    void edit(){
        if(shortcut!=null){controls();return;}
        if(full)return;
        EditText entry=new EditText(this);entry.setSingleLine();
        entry.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_VARIATION_URI);
        entry.setImeOptions(EditorInfo.IME_ACTION_GO|EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        glass(entry);entry.setMinHeight(dp(50));entry.setHintTextColor(0xff66868d);
        entry.setHint("Search or enter a website");
        entry.setText(Address.editable(url));entry.selectAll();
        AlertDialog dialog=Popup.inputs(new AlertDialog.Builder(this)
            .setTitle(fastSearch?"DuckDuckGo Lite":"DuckDuckGo")
            .setView(entry).setPositiveButton("Go",null).setNegativeButton("Cancel",null)
            .setNeutralButton(fastSearch?"Use standard":"Use Lite",null).create());
        dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
        dialog.show();entry.requestFocus();entry.selectAll();
        // A hardware keyboard can suppress automatic IME display. Allow an explicit reopen.
        entry.setOnClickListener(v->showKeyboard(entry));
        Button mode=dialog.getButton(AlertDialog.BUTTON_NEUTRAL);
        mode.setOnClickListener(v->{
            fastSearch=!fastSearch;
            getPreferences(0).edit().putBoolean("liteSearch",fastSearch).apply();
            dialog.setTitle(fastSearch?"DuckDuckGo Lite":"DuckDuckGo");
            mode.setText(fastSearch?"Use standard":"Use Lite");
            entry.requestFocus();entry.selectAll();
        });
        View go=dialog.getButton(AlertDialog.BUTTON_POSITIVE);
        go.setOnClickListener(v->{
            if(!dialog.isShowing())return;
            String dest=Address.resolve(entry.getText().toString(),fastSearch);
            if(dest==null){entry.setError("Enter a website or search term");return;}
            dialog.dismiss();open(dest);
        });
        entry.setOnEditorActionListener((v,i,k)->{
            if(i==EditorInfo.IME_ACTION_SEARCH||i==EditorInfo.IME_ACTION_GO||i==EditorInfo.IME_ACTION_DONE||
                 (k!=null&&(k.getKeyCode()==KeyEvent.KEYCODE_ENTER||k.getKeyCode()==KeyEvent.KEYCODE_NUMPAD_ENTER)&&k.getAction()==KeyEvent.ACTION_DOWN)){
                go.performClick();return true;
            }
            return false;
        });
    }
    void open(String uri){
        pendingStart=false;active=true;centered=false;hideOverlay();
        welcome.setVisibility(View.GONE);session.loadUri(uri);
        if(page.getWidth()>0)browse();else page.post(this::browse);
    }
    void browse(){
        if(!active){edit();return;}
        hideOverlay();page.requestFocus();
        pointer.setVisible(true);
        pointer.bounds(page.getWidth(),page.getHeight());
        if(!centered){
            pointer.place((page.getWidth()-pointer.getWidth())/2f,(page.getHeight()-pointer.getHeight())/2f);
            centered=true;
        }
        activity(mouse);moved(0,0);
    }
    void refreshAddress(){
        if(shortcut!=null)return;
        String display=Address.web(url)?url:url.startsWith("moz-extension:")?"uBlock Origin settings":"Search or enter a website";
        if(!TextUtils.equals(display,address.getText()))address.setText(display);
    }
    void armBar(){
        if(!bar.visible()||!hasWindowFocus()){cancelBarTimer();return;}
        if(barDue==0)toolbar.postDelayed(timeout,TopBar.TIMEOUT);
        barDue=SystemClock.uptimeMillis()+TopBar.TIMEOUT;
    }
    void hideOverlay(){
        cancelBarTimer();bar.hide();strip.setEdge(false);paintStatus();toolbar.setVisibility(View.INVISIBLE);
        arrow.setVisibility(View.INVISIBLE);pointer.setClear(scrollMode);
    }
    void controls(){
        scrollMode=false;cancelHold();
        if(full)return;
        stopMotion();bar.show(full);pointer.setVisible(false);arrow.setVisibility(View.INVISIBLE);
        refreshAddress();toolbar.setVisibility(View.VISIBLE);paintStatus();(shortcut==null?address:home).requestFocus();armBar();
    }
    void closeBar(){
        hideOverlay();
        if(active){
            if(pointer.getY()<dp(28))pointer.place(pointer.getX(),dp(32));
            browse();
        }else page.requestFocus();
    }
    void updateArrow(float x,float y){
        if(mouse||!pointer.awake())return;
        boolean edge=bar.arrow(full,pointer.visible(),y);
        if(edge){
            arrow.setX(TopBar.left(x+pointer.getWidth()*.5f,page.getWidth(),arrow.getWidth()));
            if(arrow.getVisibility()!=View.VISIBLE){arrow.setVisibility(View.VISIBLE);pointer.setClear(true);}
        }else if(arrow.getVisibility()==View.VISIBLE){
            arrow.setVisibility(View.INVISIBLE);pointer.setClear(scrollMode);
        }
    }
    @Override public void onBackPressed(){
        switch(bar.backAction(full)){
            case EXIT_VIDEO: stopMotion();session.exitFullScreen();break;
            case OPEN: controls();break;
            case CLOSE: closeBar();break;
        }
    }
    private boolean forward;
    boolean scrollMode;
    void cancelHold(){oks.clear();toolbar.removeCallbacks(holdOk);}
    final Runnable holdOk=()->{
        if(oks.isEmpty()||full||bar.visible())return;
        oks.clear();scrollMode=!scrollMode;
        pointer.setClear(scrollMode);message(scrollMode?"Scroll mode • Hold OK to stop":"Pointer mode");
    };
    static float stick(float v){
        float a=Math.max(0,Math.min(1,(Math.abs(v)-.20f)/.80f));
        return Math.copySign(a*(.25f+.75f*a),v);
    }
    private void history(boolean next){
        if(!active||full)return;
        if(next?!forward:!back){message(next?"No next page":"No previous page");return;}
        stopMotion();if(next)session.goForward();else session.goBack();centered=false;browse();
    }
    @Override public boolean dispatchTouchEvent(MotionEvent e){
        touched=!e.isFromSource(InputDevice.SOURCE_MOUSE);
        if(!touched)activity(true);
        if(bar.visible())armBar();
        return touched&&pulled(e)||super.dispatchTouchEvent(e);
    }
    private float pull=-1;
    private boolean pulling;
    /** A finger cannot point at the top edge like a mouse, so pulling down from it opens the controls. */
    private boolean pulled(MotionEvent e){
        int action=e.getActionMasked();
        if(action==MotionEvent.ACTION_DOWN){pulling=false;pull=!bar.visible()&&e.getY()<=dp(28)?e.getY():-1;}
        if(pulling)return true;
        if(action!=MotionEvent.ACTION_MOVE||pull<0||e.getPointerCount()>1||e.getY()-pull<dp(36))return false;
        pull=-1;pulling=true;
        // The page saw the finger land. Take that back, so it neither scrolls nor clicks.
        MotionEvent cancel=MotionEvent.obtain(e);cancel.setAction(MotionEvent.ACTION_CANCEL);
        super.dispatchTouchEvent(cancel);cancel.recycle();
        if(full)strip.setEdge(true);else controls();
        return true;
    }
    void showKeyboard(EditText entry){
        entry.requestFocus();
        InputMethodManager manager=getSystemService(InputMethodManager.class);
        if(manager!=null)manager.showSoftInput(entry,0);
    }
    private boolean typing(KeyEvent event){
        if(page==null||!page.hasFocus())return false;
        WindowInsets insets=page.getRootWindowInsets();
        if(Build.VERSION.SDK_INT>=30&&insets!=null&&insets.isVisible(WindowInsets.Type.ime()))return true;
        if(Build.VERSION.SDK_INT<30)return page.onCheckIsTextEditor();
        InputDevice device=event==null?null:event.getDevice();
        return device!=null&&device.getKeyboardType()==InputDevice.KEYBOARD_TYPE_ALPHABETIC
                &&!event.isFromSource(InputDevice.SOURCE_GAMEPAD)&&page.onCheckIsTextEditor();
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e){
        if(e.isFromSource(InputDevice.SOURCE_JOYSTICK)&&e.getActionMasked()==MotionEvent.ACTION_MOVE)return joystick(e);
        if(e.isFromSource(InputDevice.SOURCE_MOUSE)){
            if(e.getActionMasked()==MotionEvent.ACTION_BUTTON_PRESS&&e.getActionButton()==MotionEvent.BUTTON_TERTIARY&&!full){
                if(bar.visible())closeBar();else controls();return true;
            }
            int action=e.getActionMasked();
            if(action==MotionEvent.ACTION_SCROLL)activity(true);
            if(action==MotionEvent.ACTION_HOVER_MOVE||action==MotionEvent.ACTION_HOVER_ENTER){
                float x=e.getX(),y=e.getY();
                // A mouse shaken by the table must not take over from a remote in use.
                if(!mouse&&Math.abs(x-restX)<dp(5)&&Math.abs(y-restY)<dp(5))return super.dispatchGenericMotionEvent(e);
                restX=x;restY=y;activity(true);
                if(y<=dp(8)&&!bar.visible())strip.setEdge(true);boolean shown=arrow.getVisibility()==View.VISIBLE;
                if(bar.visible()){
                    if(y<=toolbar.getHeight()+strip.row.getHeight()+dp(12))armBar();
                }else if(bar.hover(full,x,y,dp(8),shown,arrow.getX(),arrow.getWidth(),arrow.getHeight())){
                    if(!shown||y<=dp(8))arrow.setX(TopBar.left(x,page.getWidth(),arrow.getWidth()));
                    if(!shown)arrow.setVisibility(View.VISIBLE);
                }else if(shown)arrow.setVisibility(View.INVISIBLE);
            }else if(action==MotionEvent.ACTION_HOVER_EXIT&&mouse){
                // Android can end hover just before sending the mouse button down.
                if(e.getY()<0||e.getY()>=arrow.getHeight()||e.getX()<arrow.getX()||
                    e.getX()>=arrow.getX()+arrow.getWidth())arrow.setVisibility(View.INVISIBLE);
            }
        }
        return super.dispatchGenericMotionEvent(e);
    }
    /** Play, pause and skip, for the media buttons of any remote, keyboard or headset. False when nothing here can answer. */
    private boolean media(String op,int seconds){
        if(videos.live())return videos.command(op,seconds);
        MediaSession m=activeMedia;
        if(m==null||!m.isActive())return false;
        if(seconds>0)m.seekForward();else if(seconds<0)m.seekBackward();
        else if(op.equals("toggle")?playing:op.equals("pause"))m.pause();else m.play();
        return true;
    }
    private boolean mediaKey(int k,int repeats){
        // Holding skip moves on in steps that can still be followed.
        boolean first=repeats==0,step=repeats%5==0;
        switch(k){
            case KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE:case KeyEvent.KEYCODE_HEADSETHOOK:return !first||media("toggle",0);
            case KeyEvent.KEYCODE_MEDIA_PLAY:return !first||media("play",0);
            case KeyEvent.KEYCODE_MEDIA_PAUSE:case KeyEvent.KEYCODE_MEDIA_STOP:return !first||media("pause",0);
            case KeyEvent.KEYCODE_MEDIA_FAST_FORWARD:case KeyEvent.KEYCODE_MEDIA_SKIP_FORWARD:return !step||media("seek",10);
            case KeyEvent.KEYCODE_MEDIA_REWIND:case KeyEvent.KEYCODE_MEDIA_SKIP_BACKWARD:return !step||media("seek",-10);
            case KeyEvent.KEYCODE_MEDIA_NEXT:case KeyEvent.KEYCODE_MEDIA_PREVIOUS:
                if(activeMedia==null||!activeMedia.isActive())return false;
                if(first){if(k==KeyEvent.KEYCODE_MEDIA_NEXT)activeMedia.nextTrack();else activeMedia.previousTrack();}
                return true;
            default:return false;
        }
    }
    void stopMotion(){stopMotion(SystemClock.uptimeMillis());}
    void stopMotion(long at){arrows.clear();mover=NOBODY;pointer.stop(at);}
    /** The device moving the cursor let go. Go on with an arrow that another device still holds. */
    private void release(long at){
        mover=NOBODY;pointer.stop(at);
        if(!arrows.isEmpty()){mover=arrows.device();pointer.press(arrows.key(),scrollMode&&!full,full);}
    }
    // In a menu Android turns sticks into arrows. Over a page they move the cursor.
    private boolean joystick(MotionEvent e){
        Sticks.Pad pad=sticks.of(e.getDeviceId());
        float sx=e.getAxisValue(MotionEvent.AXIS_X),sy=e.getAxisValue(MotionEvent.AXIS_Y);
        float hx=e.getAxisValue(MotionEvent.AXIS_HAT_X),hy=e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        boolean cursor=active&&!bar.visible()&&pointer.visible()&&!strip.editing&&!typing(null);
        if(!cursor||pad.passed){
            if(mover==pad.device)release(e.getEventTime());
            pad.tilted=false;
            if(pad.hat!=0&&Sticks.hat(hx,hy,pad.hat)==0)hat(pad,0,e);
            // Once Android has seen a stick leave the centre, it must also see it return.
            pad.passed=Math.max(Math.max(Math.abs(sx),Math.abs(sy)),Math.max(Math.abs(hx),Math.abs(hy)))>=.5f;
            return super.dispatchGenericMotionEvent(e);
        }
        int arrow=Sticks.hat(hx,hy,pad.hat);
        if(arrow!=pad.hat)hat(pad,arrow,e);
        float x=stick(sx),y=stick(sy),z=0;
        int axis=PadLayout.scrollAxis(e.getDevice());
        if(axis>=0)z=stick(pad.scroll(e.getAxisValue(axis)));
        if(full)z=0;
        if(x==0&&y==0&&z==0){
            pad.tilted=false;
            if(mover==pad.device&&pointer.direction()==0)release(e.getEventTime());
            return true;
        }
        // The newest movement leads. A stick already held waits until the other device is done.
        boolean fresh=!pad.tilted;pad.tilted=true;
        if(mover==pad.device?pointer.direction()!=0&&!fresh:pointer.moving()&&!fresh)return true;
        if(mover!=pad.device||pointer.direction()!=0||!pointer.moving()){mover=pad.device;activity(false);}
        float mag=x*x+y*y,norm=mag>1?1f/(float)Math.sqrt(mag):1f;
        pointer.tilt(x*norm,y*norm,z,full);return true;
    }
    /** Some controllers send the D-pad as axes. Treat it like any other arrow key of that controller. */
    private void hat(Sticks.Pad pad,int arrow,MotionEvent e){
        int old=pad.hat;pad.hat=arrow;
        for(int k:new int[]{old,arrow})if(k!=0)
            dispatchKeyEvent(new KeyEvent(e.getEventTime(),e.getEventTime(),k==arrow?KeyEvent.ACTION_DOWN:KeyEvent.ACTION_UP,k,0,0,pad.device,0,0,InputDevice.SOURCE_DPAD));
    }
    // The cursor moves on its own thread. Everything that depends on its position catches up here.
    void moved(float scrollX,float scrollY){
        if(pointer.moving()){
            if(!foreground||!hasWindowFocus()||bar.visible()||!pointer.visible()){stopMotion();return;}
            if(!pointer.awake())activity(false);
        }
        float y=pointer.getY();
        if(y<=dp(8)&&!bar.visible()&&!mouse)strip.setEdge(true);
        if(y==0||arrow.getVisibility()==View.VISIBLE)updateArrow(pointer.getX(),y);
        if(strip.row.isShown())strip.aim();
        scrollPage(scrollX,scrollY);
    }
    // Send wheel movement to Gecko's scrolling thread. scrollBy waits for page scripts, which
    // stutters while a site loads or plays video.
    private void scrollPage(float x,float y){
        if(x==0&&y==0)return;
        PanZoomController scroller=session.getPanZoomController();
        float unit=scroller.getScrollFactor();
        if(unit<=0)return;
        MotionEvent.PointerProperties id=new MotionEvent.PointerProperties();
        id.id=0;id.toolType=MotionEvent.TOOL_TYPE_MOUSE;
        MotionEvent.PointerCoords at=new MotionEvent.PointerCoords();
        at.x=pointer.getX()+pointer.getWidth()/2f;at.y=pointer.getY()+pointer.getHeight()/2f;
        // Gecko reads a positive horizontal axis as left, the opposite of vertical.
        at.setAxisValue(MotionEvent.AXIS_HSCROLL,-x/unit);at.setAxisValue(MotionEvent.AXIS_VSCROLL,-y/unit);
        long now=SystemClock.uptimeMillis();
        MotionEvent e=MotionEvent.obtain(now,now,MotionEvent.ACTION_SCROLL,1,new MotionEvent.PointerProperties[]{id},
            new MotionEvent.PointerCoords[]{at},0,0,1,1,0,0,InputDevice.SOURCE_MOUSE,0);
        scroller.onMotionEvent(e);e.recycle();
    }
    void click(){
        long now=SystemClock.uptimeMillis();
        float x=pointer.getX()+pointer.getWidth()/2f,y=pointer.getY()+pointer.getHeight()/2f;
        for(int action:new int[]{MotionEvent.ACTION_DOWN,MotionEvent.ACTION_UP}){
            MotionEvent e=MotionEvent.obtain(now,now,action,x,y,0);
            e.setSource(InputDevice.SOURCE_TOUCHSCREEN);page.onTouchEvent(e);e.recycle();
        }
    }
    @Override public boolean dispatchKeyEvent(KeyEvent pressed){
        KeyEvent e=PadLayout.event(pressed);
        int k=e.getKeyCode(),by=e.getDeviceId();boolean down=e.getAction()==KeyEvent.ACTION_DOWN;
        if(down&&mediaKey(k,e.getRepeatCount()))return true;
        if(!full&&typing(e)&&k!=KeyEvent.KEYCODE_MENU&&k!=KeyEvent.KEYCODE_F6&&k!=KeyEvent.KEYCODE_BUTTON_START){
            cancelHold();stopMotion();
            if(k==KeyEvent.KEYCODE_BUTTON_B||k==KeyEvent.KEYCODE_ESCAPE||k==KeyEvent.KEYCODE_BACK){
                if(down&&e.getRepeatCount()==0){
                    InputMethodManager manager=getSystemService(InputMethodManager.class);
                    if(manager!=null)manager.hideSoftInputFromWindow(page.getWindowToken(),0);
                    controls();
                }
                return true;
            }
            // Without a PlayStation driver Android would turn ✕ into Back here.
            return k==KeyEvent.KEYCODE_BUTTON_A&&e!=pressed||super.dispatchKeyEvent(e);
        }
        if(k==KeyEvent.KEYCODE_BUTTON_B)k=KeyEvent.KEYCODE_ESCAPE;
        if(k==KeyEvent.KEYCODE_NUMPAD_ENTER)k=KeyEvent.KEYCODE_ENTER;
        if(strip!=null&&strip.key(k,down,e.getRepeatCount())){
            if(!down){captured.remove(by,k);unpress(by,k,e.getEventTime());}
            return true;
        }
        if(k==KeyEvent.KEYCODE_BUTTON_START||k==KeyEvent.KEYCODE_F6)k=KeyEvent.KEYCODE_MENU;
        if(k==KeyEvent.KEYCODE_BUTTON_Y&&!full)k=KeyEvent.KEYCODE_SEARCH;
        if(full&&(k==KeyEvent.KEYCODE_BUTTON_X||k==KeyEvent.KEYCODE_BUTTON_L1||k==KeyEvent.KEYCODE_BUTTON_R1||k==KeyEvent.KEYCODE_BUTTON_Y)){
            // Left alone, Android turns X into a click and Y into Back, which closed the video.
            if(down&&k==KeyEvent.KEYCODE_BUTTON_X){if(e.getRepeatCount()==0&&!media("toggle",0)){activity(false);click();}}
            else if(down&&k!=KeyEvent.KEYCODE_BUTTON_Y&&e.getRepeatCount()%5==0)media("seek",k==KeyEvent.KEYCODE_BUTTON_L1?-10:10);
            return true;
        }
        if(!full){
            boolean firstPress=down&&e.getRepeatCount()==0;
            if(k==KeyEvent.KEYCODE_BUTTON_L1||k==KeyEvent.KEYCODE_BUTTON_R1||k==KeyEvent.KEYCODE_FORWARD||
                (e.isAltPressed()&&(k==KeyEvent.KEYCODE_DPAD_LEFT||k==KeyEvent.KEYCODE_DPAD_RIGHT))){
                if(firstPress)history(k!=KeyEvent.KEYCODE_BUTTON_L1&&k!=KeyEvent.KEYCODE_DPAD_LEFT);
                return true;
            }
            if(k==KeyEvent.KEYCODE_F5||k==KeyEvent.KEYCODE_BUTTON_X||(e.isCtrlPressed()&&k==KeyEvent.KEYCODE_R)){
                if(firstPress&&active){stopMotion();session.reload();browse();}return true;
            }
            if(e.isAltPressed()&&k==KeyEvent.KEYCODE_MOVE_HOME){if(firstPress)home.performClick();return true;}
        }
        if(k==KeyEvent.KEYCODE_BACK||k==KeyEvent.KEYCODE_ESCAPE){
            if(down&&e.getRepeatCount()==0)onBackPressed();
            return true;
        }
        if((k>=KeyEvent.KEYCODE_DPAD_UP&&k<=KeyEvent.KEYCODE_DPAD_CENTER||
                k==KeyEvent.KEYCODE_ENTER||k==KeyEvent.KEYCODE_BUTTON_A)){
            activity(false);
        }
        if(captured.has(by,k)){
            if(down&&e.getRepeatCount()!=0)return true;
            captured.remove(by,k);
            if(!down)return true;
        }
        boolean first=down&&e.getRepeatCount()==0;
        if(!full&&(k==KeyEvent.KEYCODE_SEARCH||(k==KeyEvent.KEYCODE_L&&e.isCtrlPressed()))){
            if(first){stopMotion();edit();}return true;
        }
        if(!full&&k==KeyEvent.KEYCODE_MENU){if(first){if(bar.visible())closeBar();else controls();}return true;}
        boolean ok=k==KeyEvent.KEYCODE_DPAD_CENTER||k==KeyEvent.KEYCODE_ENTER||k==KeyEvent.KEYCODE_BUTTON_A;
        if(bar.visible()){
            if(down)armBar();
            if(k==KeyEvent.KEYCODE_DPAD_DOWN){if(first){captured.add(by,k);closeBar();}return true;}
            // After a finger, Android's fallback for A is what brings the focus back.
            KeyEvent menu=e==pressed&&k==KeyEvent.KEYCODE_BUTTON_A&&toolbar.isInTouchMode()?e:PadLayout.menu(pressed);
            return menu==null||super.dispatchKeyEvent(menu);
        }
        if(!active){
            if(first&&k==KeyEvent.KEYCODE_DPAD_UP){captured.add(by,k);controls();return true;}
            if(ok){if(first)edit();return true;}
        }
        if(!pointer.visible())return super.dispatchKeyEvent(e);
        if(ok&&first&&strip.row.isShown()&&!scrollMode){
            Button hit=strip.aim();
            if(hit!=null){
                captured.add(by,k);stopMotion();cancelHold();strip.setEdge(true);
                hit.performClick();return true;
            }
        }
        if(ok&&arrow.getVisibility()==View.VISIBLE){
            if(first){captured.add(by,k);controls();}return true;
        }

        switch(k){
            case KeyEvent.KEYCODE_DPAD_UP:case KeyEvent.KEYCODE_DPAD_DOWN:
            case KeyEvent.KEYCODE_DPAD_LEFT:case KeyEvent.KEYCODE_DPAD_RIGHT:
                if(!down)unpress(by,k,e.getEventTime());
                else if(e.getRepeatCount()==0){
                    pointer.stop(e.getEventTime());arrows.add(by,k);mover=by;pointer.press(k,scrollMode&&!full,full);
                }
                return true;
            case KeyEvent.KEYCODE_DPAD_CENTER:case KeyEvent.KEYCODE_BUTTON_A:case KeyEvent.KEYCODE_ENTER:
                if(first){
                    // Click where this device stopped. Leave the cursor to anyone else who is moving it.
                    if(mover==by)stopMotion(e.getEventTime());
                    oks.add(by,k);toolbar.removeCallbacks(holdOk);toolbar.postDelayed(holdOk,550);
                }else if(!down&&oks.remove(by,k)){
                    if(oks.isEmpty())cancelHold();
                    if(!e.isCanceled())click();
                }
                return true;
            default:return super.dispatchKeyEvent(e);
        }
    }
    private void unpress(int by,int k,long at){
        arrows.remove(by,k);
        if(mover==by&&pointer.direction()==k)release(at);
    }
    @Override protected void onActivityResult(int request,int result,android.content.Intent data){
        if(request==6125){
            if(result==RESULT_OK){message("Source saved to My List");if(sourceId!=null)finish();}
            return;
        }
        if(request==6124){message(result==RESULT_OK?"Saved to Home and Media":"Unable to save website");return;}
        if(!updates.permissionResult(request))super.onActivityResult(request,result,data);
    }
    // A My List launch supplies a random one-session identifier. Never send the URL or title.
    String visit;
    private long started,elapsed;
    private void reportVisit(){
        if(visit==null||started==0)return;
        elapsed+=Math.max(0,SystemClock.elapsedRealtime()-started);
        started=0;
        try{
            if(getPackageManager().checkSignatures(getPackageName(),"tv.cove.launcher")!=android.content.pm.PackageManager.SIGNATURE_MATCH)return;
            sendBroadcast(new android.content.Intent("tv.cove.VISIT")
                .setClassName("tv.cove.launcher","tv.cove.home.VisitReceiver")
                .putExtra("visit",visit).putExtra("elapsed",clock.known()&&played?Math.max(1,position()):viewing.watched()>0?viewing.watched():elapsed).putExtra("timedPlayback",clock.known()&&played||viewing.watched()>0).putExtra("manualS",strip.manual?strip.s:0).putExtra("manualE",strip.manual?strip.n:0).putExtra("confirmedSteps",confirmedSteps).putExtra("declined",declined).putExtra("answer",check.answer()));
        }catch(RuntimeException ignored){}
    }
    @Override protected void onPause(){cancelHold();noteProgress();saveLate();{if(sourceId==null&&!declined&&!strip.manual&&!check.quiet)viewing.report(this);reportVisit();}updates.pause();stopMotion();cancelBarTimer();menu.cancel();foreground=false;paintStatus();hideCursors();keepAwake();session.setPriorityHint(GeckoSession.PRIORITY_DEFAULT);session.setActive(false);super.onPause();}
    @Override protected void onResume(){super.onResume();if(visit!=null)started=SystemClock.elapsedRealtime();session.setPriorityHint(GeckoSession.PRIORITY_HIGH);session.setActive(true);updates.resume();foreground=true;if(playing)viewing.play();paintStatus();keepAwake();activity(mouse);}
    @Override protected void onDestroy(){
        toolbar.removeCallbacks(askEpisode);check.close();prompt.close();status.removeCallbacks(refreshStatus);updates.close();cancelBarTimer();menu.cancel();surface.removeCallbacks(mouseTimer);session.setMediaSessionDelegate(null);
        extensions.setPromptDelegate(null);extensions.setExtensionProcessDelegate(null);
        getSystemService(InputManager.class).unregisterInputDeviceListener(devices);
        pointer.close();page.releaseSession();session.close();super.onDestroy();
    }
}

