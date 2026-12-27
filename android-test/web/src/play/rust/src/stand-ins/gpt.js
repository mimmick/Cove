// Answers calls to Google's ad tags without loading or showing anything.
(()=>{
 const nothing=()=>{},self=function(){return this},none=()=>null,list=()=>[];
 const service={addEventListener:self,removeEventListener:nothing,getTargeting:list,getTargetingKeys:list,setTargeting:self,clearTargeting:self,set:self,get:none,getSlots:list,refresh:nothing,clear:nothing,display:nothing,enableSingleRequest:()=>true,enableLazyLoad:nothing,disableInitialLoad:nothing,collapseEmptyDivs:()=>true,setPrivacySettings:self,setRequestNonPersonalizedAds:self,setCentering:nothing,setPublisherProvidedId:self,updateCorrelator:nothing,isInitialLoadDisabled:()=>true};
 const slot=(path,size,id)=>({addService:self,clearCategoryExclusions:self,clearTargeting:self,defineSizeMapping:self,get:none,getAdUnitPath:()=>path||'',getAttributeKeys:list,getCategoryExclusions:list,getDomId:()=>id||'',getSlotElementId:()=>id||'',getResponseInformation:none,getSizes:list,getTargeting:list,getTargetingKeys:list,set:self,setCategoryExclusion:self,setClickUrl:self,setCollapseEmptyDiv:self,setConfig:self,setTargeting:self,updateTargetingFromMap:self});
 const old=window.googletag||{},waiting=Array.isArray(old.cmd)?old.cmd:[];
 const run=f=>{try{if(typeof f==='function')f.call(window.googletag)}catch(_){}return 1};
 window.googletag=Object.assign(old,{apiReady:true,pubadsReady:true,pubads:()=>service,companionAds:()=>service,content:()=>service,defineSlot:slot,defineOutOfPageSlot:(path,id)=>slot(path,[],id),destroySlots:()=>true,display:nothing,enableServices:nothing,disablePublisherConsole:nothing,openConsole:nothing,getVersion:()=>'',setAdIframeTitle:nothing,setConfig:nothing,sizeMapping:()=>({addSize:self,build:none}),enums:{OutOfPageFormat:{},RewardedSlotClosedEvent:{}},cmd:{push:(...all)=>{all.forEach(run);return 1}}});
 waiting.forEach(run)
})();
