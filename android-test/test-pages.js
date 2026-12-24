// Runs clues.js in a real browser on pages laid out like streaming sites. Needs Playwright: node test-pages.js | java ... EpisodePageTest
const {chromium}=require('playwright'),fs=require('fs');
const script=fs.readFileSync(__dirname+'/web/src/main/assets/player/clues.js','utf8');
const list=(on,extra='')=>'<ul class="episodes">'+["Pilot","Cat's in the Bag...","...And the Bag's in the River","Cancer Man"].map((t,i)=>`<li class="episode${i+1===on?' active':''}"${extra}>${i+1}. ${t}</li>`).join('')+'</ul>';
// name, saved episode, expected answer, page address, document title, body, media title, head
const pages=[
 ['title in the page title','1x2','same','/v/8812',"Breaking Bad - Cat's in the Bag",''],
 ['title from the video','1x2','same','/v/8812','MyStream','',"Cat's in the Bag"],
 ['code from the video','1x2','same','/v/8812','MyStream','','Breaking Bad S01E02'],
 ['highlighted episode','1x2','same','/v/8812','Watch Breaking Bad',list(2)],
 ['highlighted later episode','1x2','S1E3','/v/8812','Watch Breaking Bad',list(3)],
 ['highlighted earlier episode','1x2','S1E1','/v/8812','Watch Breaking Bad',list(1)],
 ['list without a highlight','1x2','title','/v/8812','Watch Breaking Bad',list(0)],
 ['list without a highlight or show','1x2','none','/v/8812','MyStream',list(0)],
 ['address /tv/id/season/episode','1x2','same','/tv/1396/1/2','Breaking Bad',''],
 ['address /tv/id/season/episode moved on','1x2','S1E3','/tv/1396/1/3','Breaking Bad',''],
 ['address /tv/id/season-episode','2x4','same','/embed/tv/1396/2-4','Player',''],
 ['address only gives an id','1x2','title','/tv/1396','Breaking Bad',''],
 ['address season-1-episode-2','1x2','same','/watch/breaking-bad-season-1-episode-2','Free TV',''],
 ['address season-2/episode-4','1x2','S2E4','/breaking-bad/season-2/episode-4','Free TV',''],
 ['address s01e02','1x2','same','/breaking-bad-s01e02.html','Free TV',''],
 ['address 1x02 with title','1x2','same','/breaking-bad-1x02-cats-in-the-bag/','Free TV',''],
 ['address title only','1x4','same','/breaking-bad/cancer-man','Free TV',''],
 ['query season and episode','2x3','same','/play?id=1396&season=2&episode=3','Player',''],
 ['query s and e','2x3','same','/play?id=1396&s=2&e=3','Player',''],
 ['query ep only','1x2','S1E5','/play?id=1396&ep=5','Player',''],
 ['query e is not a number','1x2','none','/play?e=abc&s=x','Player',''],
 ['hash route','1x2','same','/#/tv/1396/1/2','App',''],
 ['dropdowns','2x4','same','/v/1','Breaking Bad','<select name="season"><option>Season 1<option selected>Season 2</select><select name="episode"><option>Episode 3<option selected>Episode 4</select>'],
 ['dropdowns on another season','1x4','S2E4','/v/1','Breaking Bad','<select name="season"><option>Season 1<option selected>Season 2</select><select name="episode"><option>Episode 3<option selected>Episode 4</select>'],
 ['season list with full episode labels','1x4','S2E4','/v/1','Breaking Bad','<ul class="seasons"><li>Season 1<li class="active">Season 2</ul><div class="ep-item active">Episode 4 - Unknown name</div>'],
 ['title that starts with a number','1x4','S1E7','/v/1','Breaking Bad','<li class="episode active">4 Days Out</li><li class="episode active">A No-Rough-Stuff-Type Deal</li>'],
 ['number and title in separate elements','1x2','S1E4','/v/1','Breaking Bad','<li class="episode active"><span>4</span><span>Something new</span></li>'],
 ['aria tabs and buttons','1x2','S1E4','/v/1','Breaking Bad','<div role="tablist" aria-label="Seasons"><button role="tab" aria-selected="true">Season 1</button></div><div aria-label="Episodes"><button>3</button><button aria-current="true">4</button></div>'],
 ['number buttons in episode list','1x2','same','/v/1','Breaking Bad','<div id="episodes"><a>1</a><a class="active">2</a><a>3</a></div>'],
 ['menu highlight is not an episode','1x2','title','/v/1','Breaking Bad','<nav><a class="active">Home</a><a>Movies</a></nav><div class="server active">Server 3</div>'],
 ['heading','1x2','same','/v/1','Free TV',"<h1>Breaking Bad</h1><h2>S1 E2 · Cat's in the Bag...</h2>"],
 ['heading on another season','1x2','S2E8','/v/1','Free TV','<h1>Breaking Bad</h1><h2>Better Call Saul</h2>'],
 ['next episode heading is ignored','1x2','title','/v/1','Breaking Bad','<h2>Next episode: Cancer Man</h2><h2>Up next: Gray Matter</h2><h2>Related: Breakage</h2>'],
 ['sharing title','1x2','same','/v/1','Free TV','','','<meta property="og:title" content="Breaking Bad: Season 1 Episode 2">'],
 ['old sharing title, new highlight','1x2','S1E3','/v/1','Free TV',list(3),'','<meta property="og:title" content="Breaking Bad: Season 1 Episode 2">'],
 ['old sharing title, new video title','1x2','S1E4','/v/1','Free TV','','Cancer Man','<meta property="og:title" content="Breaking Bad: Season 1 Episode 2">'],
 ['page title wins over a highlight','1x2','same','/v/1',"Breaking Bad: Cat's in the Bag",list(4)],
 ['nothing at all','1x2','none','/v/8812','',''],
 ['site name only','1x2','none','/v/8812','MyStream - Free Movies & TV','<h1>MyStream</h1>'],
 ['show name only','1x2','title','/v/8812','Breaking Bad (TV Series 2008-2013)','<h1>Breaking Bad</h1>'],
 ['show name in the heading only','1x2','title','/v/8812','MyStream','<h1>Breaking Bad</h1>'],
 ['advert title','1x2','title','/v/8812','Breaking Bad','','Advertisement'],
 ['another saved show with a code','1x2','Severance','/v/1','Severance S1E2',''],
 ['another saved show by name','1x2','Severance','/v/1','Severance | MyStream',''],
 ['another saved show, longer name','1x2','The Office','/v/1','Watch The Office Online Free',''],
 ['another saved show, one word','1x2','Dark','/v/1','Dark - Season 1 Episode 2',''],
 ['a saved movie','1x2','Inception','/v/1','Inception (2010)'.replace(' (2010)',''),''],
 ['everyday words are not saved shows','1x2','none','/v/1','Thank you for watching in the dark',''],
 ['part of this show name is not another show','1x2','title','/v/1','Breaking Bad',''],
 ['a show that is not saved','1x2','none','/v/1','Game of Thrones','<h1>Game of Thrones</h1>'],
 ['a movie that is not saved','1x2','none','/movie/603','The Matrix (1999)','<h1>The Matrix</h1>'],
 ['capital letters and symbols','1x3','same','/v/1','BREAKING BAD » ...AND THE BAG’S IN THE RIVER «',''],
 ['file name','1x6','same','/v/1','Index of /','','Breaking.Bad.S01E06.Crazy.Handful.of.Nothin.1080p.BluRay.x264.mkv'],
 ['episode number that does not exist','1x2','title','/tv/1396/7/45','Breaking Bad',''],
 ['very large page','1x2','same','/v/1','Breaking Bad','<div class="card active"><p>x</p></div>'.repeat(180)+list(2)],
 ['huge highlighted container','1x2','title','/v/1','Breaking Bad','<div class="episodes active">'+'<p>Cancer Man</p>'.repeat(40)+'</div>'],
 ['svg and odd elements','1x2','same','/v/1','Breaking Bad','<svg class="active"><g class="current"/></svg>'+list(2)],
];
(async()=>{
 const browser=await chromium.launch(),page=await browser.newPage();let slow=0;
 const html=new Map();
 await page.route('**/*',r=>r.fulfill({contentType:'text/html; charset=utf-8',body:html.get('now')}));
 for(const [name,at,want,path,title,body,media='',head=''] of pages){
  html.set('now','<!doctype html><title>'+title+'</title>'+head+body);
  await page.goto('about:blank');await page.goto('https://tv.example'+path);
  const {clues,ms}=await page.evaluate(code=>{const f=new Function(code+';return readClues()'),t=performance.now(),clues=f();return {clues,ms:performance.now()-t}},script);
  slow=Math.max(slow,ms);
  console.log([name,at,want,[media,'',title,''].join('\u0001'),clues.join('\u0001')].map(s=>s.replace(/[\t\n]/g,' ')).join('\t'))
 }
 console.error('Slowest page read '+slow.toFixed(1)+' ms');await browser.close()
})();
