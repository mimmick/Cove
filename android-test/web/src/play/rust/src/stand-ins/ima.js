// Google's video ad library without adverts: it reports that there is nothing to show, so players go on to the video.
(()=>{
 if(window.google&&window.google.ima&&window.google.ima.VERSION)return;
 const nothing=()=>{};
 class Target{
  constructor(){this.heard=new Map()}
  addEventListener(types,f,_,scope){for(const t of [].concat(types)){if(!this.heard.has(t))this.heard.set(t,[]);this.heard.get(t).push([f,scope])}}
  removeEventListener(types,f){for(const t of [].concat(types))this.heard.set(t,(this.heard.get(t)||[]).filter(x=>x[0]!==f))}
  tell(event){for(const [f,scope] of [...this.heard.get(event.type)||[]])try{f.call(scope||this,event)}catch(_){}}
 }
 const events={AD_BREAK_READY:'adBreakReady',AD_BUFFERING:'adBuffering',AD_CAN_PLAY:'adCanPlay',AD_METADATA:'adMetadata',AD_PROGRESS:'adProgress',ALL_ADS_COMPLETED:'allAdsCompleted',CLICK:'click',COMPLETE:'complete',CONTENT_PAUSE_REQUESTED:'contentPauseRequested',CONTENT_RESUME_REQUESTED:'contentResumeRequested',DURATION_CHANGE:'durationChange',EXPANDED_CHANGED:'expandedChanged',FIRST_QUARTILE:'firstQuartile',IMPRESSION:'impression',INTERACTION:'interaction',LINEAR_CHANGED:'linearChanged',LOADED:'loaded',LOG:'log',MIDPOINT:'midpoint',PAUSED:'pause',RESUMED:'resume',SKIPPABLE_STATE_CHANGED:'skippableStateChanged',SKIPPED:'skip',STARTED:'start',THIRD_QUARTILE:'thirdQuartile',USER_CLOSE:'userClose',VIDEO_CLICKED:'videoClicked',VIDEO_ICON_CLICKED:'videoIconClicked',VIEWABLE_IMPRESSION:'viewable_impression',VOLUME_CHANGED:'volumeChange',VOLUME_MUTED:'mute'};
 class AdEvent{constructor(type,ad){this.type=type;this.ad=ad}getAd(){return this.ad||null}getAdData(){return {}}}
 AdEvent.Type=events;
 class AdError extends Error{getErrorCode(){return 1009}getVastErrorCode(){return 303}getMessage(){return this.message}getType(){return 'adLoadError'}getInnerError(){return null}}
 AdError.Type={AD_LOAD:'adLoadError',AD_PLAY:'adPlayError'};
 AdError.ErrorCode={VAST_EMPTY_RESPONSE:1009,VAST_NO_ADS_AFTER_WRAPPER:303,ADS_REQUEST_NETWORK_ERROR:1012,UNKNOWN_ERROR:900};
 class AdErrorEvent{constructor(error,context){this.type='adError';this.error=error;this.context=context}getError(){return this.error}getUserRequestContext(){return this.context}}
 AdErrorEvent.Type={AD_ERROR:'adError'};
 class Settings{constructor(){return new Proxy(this,{get:(o,k)=>k in o||typeof k==='symbol'?o[k]:/^(set|is)/.test(k)?()=>false:undefined})}setLocale(){}setVpaidMode(){}getLocale(){return ''}getCompanionBackfill(){return ''}getNumRedirects(){return 0}getPlayerType(){return ''}getPlayerVersion(){return ''}getPpid(){return ''}getVpaidMode(){return 0}getDisableCustomPlaybackForIOS10Plus(){return false}getFeatureFlags(){return {}}}
 Settings.CompanionBackfillMode={ALWAYS:'always',ON_MASTER_AD:'on_master_ad'};
 Settings.VpaidMode={DISABLED:0,ENABLED:1,INSECURE:2};
 class AdsLoader extends Target{
  constructor(){super();this.settings=new Settings()}
  contentComplete(){}destroy(){this.heard.clear()}getSettings(){return this.settings}getVersion(){return '3'}
  requestAds(request,context){setTimeout(()=>this.tell(new AdErrorEvent(new AdError('No adverts'),context)),1)}
 }
 class AdDisplayContainer{destroy(){}initialize(){}}
 class AdsManagerLoadedEvent{}AdsManagerLoadedEvent.Type={ADS_MANAGER_LOADED:'adsManagerLoaded'};
 class AdsManager extends Target{collapse(){}configureAdsManager(){}destroy(){}discardAdBreak(){}expand(){}focus(){}getAdSkippableState(){return false}getCuePoints(){return []}getCurrentAd(){return null}getRemainingTime(){return 0}getVolume(){return 1}init(){}isCustomClickTrackingUsed(){return false}isCustomPlaybackUsed(){return false}pause(){}resize(){}resume(){}setVolume(){}skip(){}start(){setTimeout(()=>this.tell(new AdEvent(events.ALL_ADS_COMPLETED)),1)}stop(){}updateAdsRenderingSettings(){}}
 class AdsRequest{setAdWillAutoPlay(){}setAdWillPlayMuted(){}setContinuousPlayback(){}}
 class AdsRenderingSettings{}
 class CompanionAdSelectionSettings{}
 Object.assign(CompanionAdSelectionSettings,{CreativeType:{ALL:'All',FLASH:'Flash',IMAGE:'Image'},ResourceType:{ALL:'All',HTML:'Html',IFRAME:'IFrame',STATIC:'Static'},SizeCriteria:{IGNORE:'IgnoreSize',SELECT_EXACT_MATCH:'SelectExactMatch',SELECT_NEAR_MATCH:'SelectNearMatch'}});
 window.google=window.google||{};
 window.google.ima={VERSION:'3',AdDisplayContainer,AdError,AdErrorEvent,AdEvent,AdsLoader,AdsManager,AdsManagerLoadedEvent,AdsRenderingSettings,AdsRequest,CompanionAdSelectionSettings,ImaSdkSettings:Settings,settings:new Settings(),UiElements:{AD_ATTRIBUTION:'adAttribution',COUNTDOWN:'countdown'},ViewMode:{FULLSCREEN:'fullscreen',NORMAL:'normal'},OmidAccessMode:{DOMAIN:'domain',FULL:'full',LIMITED:'limited'},dai:{api:{}}}
})();
