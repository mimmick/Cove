// The functions that the shared pages expect from the app around them, answered by Cove for Windows.
(()=>{
 const host=chrome.webview.hostObjects.sync.cove;
 const ask=(name,...args)=>{const s=host.ask(name,JSON.stringify(args));return s?JSON.parse(s):null};
 const cove={};
 for(const name of ['watchStamp','detectedShows','webDetection','consumeWeb','sourceRevision','library','saveLibrary','profileState','profileApply','profileReload','profileSignIn','profileCloud','profileForget','returnVisit','liveReturnVisit','openTitle','browseSource','listURL',
  'subscriptions','disneyOpen','openSubscription','listFetch','listImage','trailer','poster','board','saveBoard','pauseScores','cachedCover','bannerScores','homeScores','scores',
  'sites','site','loadMedia','files','connect','apps','appsRevision','read','save','launch'])cove[name]=(...args)=>ask(name,...args);
 cove.launchPin=cove.launch;
 cove.listOpen=(url,title,focus)=>ask('openTitle',url,title,focus);
 cove.compactArt=()=>false;
 // Dialogs are drawn by windows.js.
 cove.profileInput=(label,value,cap)=>Win.input(label,value,cap,'Save',v=>CoveProfiles.input(v));
 cove.listInput=(label,value,cap)=>Win.input(label,value,cap,cap===100?'Search':'Save',v=>myList.input(v),cap===4096?'A website address':'');
 cove.searchBoard=()=>Win.input('Find a favorite','',60,'Search',boardSearch,'Team, league or event');
 cove.addShow=()=>Win.input('Episode reminders','',60,'Add',boardSearch,'Show title or keyword');
 cove.gallerySettings=()=>Win.gallery();
 cove.ambient=()=>Win.saver();
 cove.exit=()=>Win.leave();
 cove.getService=name=>Win.service(name);
 cove.about=ask('ready');
 cove.version=()=>cove.about.version;
 cove.ask=ask;
 window.Cove=cove
})();
