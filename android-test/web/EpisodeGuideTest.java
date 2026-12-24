package tv.cove.browser;
import java.util.*;
class EpisodeGuideTest{
    static int ran,wrong;
    static String record(int season,String... titles){return season+"\u001f"+String.join("\u001f",titles)+"\u001e";}
    static void expect(EpisodeGuide g,int s,int n,String want,String... texts){
        int r=g.check(texts,s,n);ran++;
        String got=r==EpisodeGuide.NONE?"none":r==EpisodeGuide.TITLE?"title":r==EpisodeGuide.SAME?"same":"S"+g.season+"E"+g.episode;
        if(!got.equals(want)){wrong++;System.out.println("S"+s+"E"+n+" "+Arrays.toString(texts)+" gave "+got+", expected "+want);}
    }
    public static void main(String[] args){
        String[] six=new String[16];Arrays.fill(six,"");six[0]="Live Free or Die";six[13]="Ozymandias";six[15]="Felina";
        EpisodeGuide bad=new EpisodeGuide(
            record(1,"Pilot","Cat's in the Bag...","...And the Bag's in the River","Cancer Man","Gray Matter","Crazy Handful of Nothin'","A No-Rough-Stuff-Type Deal")+
            record(2,"Seven Thirty-Seven","Grilled","Bit by a Dead Bee","Down","Breakage","Peekaboo","Negro y Azul","Better Call Saul","4 Days Out","Over","Mandala","Phoenix","ABQ")+
            record(3,"No Más","Caballo sin Nombre","I.F.T.","Green Light","Más","Sunset","One Minute","I See You","Kafkaesque","Fly","Abiquiu","Half Measures","Full Measure")+
            record(5,six),"Breaking Bad","");
        // Expected episode by title.
        expect(bad,1,2,"same","Watch Breaking Bad Cat's in the Bag... Online Free");
        expect(bad,1,2,"same","Cats in the Bag");
        expect(bad,1,2,"same","CAT’S IN THE BAG…");
        expect(bad,1,2,"same","breaking_bad.1x02.cats_in_the_bag.720p.mkv");
        expect(bad,1,1,"same","Breaking Bad - Pilot");
        expect(bad,1,1,"same","Pilot | Breaking Bad | Netflix");
        expect(bad,1,1,"same","Breaking Bad S1E1 Pilot Online Free HD");
        expect(bad,3,1,"same","No Mas");
        expect(bad,3,1,"same","Breaking Bad: No Más");
        expect(bad,2,9,"same","4 Days Out");
        expect(bad,3,3,"same","Breaking Bad: I.F.T.");
        // Expected episode by number.
        for(String t:new String[]{"Breaking Bad S01E02","Breaking Bad s1 e2","Breaking Bad Season 1 Episode 2","Breaking Bad 1x02","Season 1, Ep. 2","Breaking Bad - Season 1 | Episode 2","Breaking Bad Episode 2","Breaking.Bad.S01E02.1080p.WEB.mp4","Season 1 · Episode 2","S1:E2"})
            expect(bad,1,2,"same",t);
        // A different numbering on the site does not matter when the title is right.
        expect(bad,2,1,"same","Breaking Bad S1E8 Seven Thirty-Seven");
        // One source is right, the others are silent or unhelpful.
        expect(bad,1,2,"same","Now Playing","","Breaking Bad","Cat's in the Bag");
        expect(bad,1,2,"same",null,"","S1E2");
        // Neighbours.
        expect(bad,1,2,"S1E3","Breaking Bad - ...And the Bag's in the River");
        expect(bad,1,3,"S1E2","Breaking Bad - Cat's in the Bag");
        expect(bad,1,1,"S1E7","A No-Rough-Stuff-Type Deal");
        expect(bad,1,7,"S1E1","Breaking Bad | Pilot");
        // Other seasons.
        expect(bad,1,2,"S2E8","Better Call Saul - Breaking Bad");
        expect(bad,1,2,"S5E14","Ozymandias");
        expect(bad,5,14,"S1E4","Watch Cancer Man free");
        expect(bad,3,1,"S5E1","Live Free or Die");
        expect(bad,1,2,"S2E5","Breaking Bad Season 2 Episode 5");
        expect(bad,1,2,"S1E6","Breaking Bad Episode 6");
        // Numbers that do not exist are not trusted.
        expect(bad,1,2,"title","Breaking Bad S9E9");
        expect(bad,1,2,"none","S4E1");
        expect(bad,1,2,"title","Breaking Bad Episode 62");
        // Nothing useful.
        expect(bad,1,2,"none","MyStream Player","","Loading...");
        expect(bad,1,2,"none");
        expect(bad,1,2,"none","Severance S9E1");
        expect(bad,1,2,"title","Watch Breaking Bad Online Free");
        expect(bad,1,2,"title","breaking bad (2008) 1080p");
        // Everyday words must not pass for short titles such as Down, Over, Fly, Grilled or Más.
        expect(bad,1,2,"none","Sit Down and Watch");
        expect(bad,1,2,"none","The Night Is Over Now");
        expect(bad,1,2,"none","Fly Me to the Moon");
        expect(bad,1,2,"none","Downloads");
        expect(bad,1,2,"S2E4","Breaking Bad | Down");
        expect(bad,1,2,"S3E10","Breaking Bad: Fly");
        expect(bad,1,2,"none","Felinas");
        // The first source that knows wins, but the expected episode always wins.
        expect(bad,1,2,"S5E16","Felina","Better Call Saul");
        expect(bad,1,2,"same","Felina","Cat's in the Bag");

        // Repeated and overlapping titles.
        EpisodeGuide storm=new EpisodeGuide(
            record(1,"Arrival","The Storm","The Storm, Part Two","Homecoming","Arrival")+
            record(2,"Shadows","Homecoming","Beneath","The Return")+
            record(3,"Night One","Homecoming","Homecoming","The Storm"),"Harbor","");
        expect(storm,1,2,"same","Harbor - The Storm");
        expect(storm,1,2,"S1E3","Harbor - The Storm, Part Two");
        expect(storm,1,3,"same","Harbor - The Storm Part Two");
        expect(storm,1,3,"S1E2","Harbor - The Storm");
        expect(storm,1,2,"S1E4","Harbor - Homecoming");
        expect(storm,2,1,"S2E2","Harbor - Homecoming");
        expect(storm,3,4,"S3E3","Harbor - Homecoming");
        expect(storm,1,3,"S1E5","Harbor | Arrival");
        expect(storm,1,4,"S1E5","Harbor | Arrival");
        expect(storm,1,2,"S1E1","Harbor | Arrival");
        expect(storm,2,4,"S3E4","Harbor | The Storm");

        // An episode named like the show, and a show whose name is an everyday word or a number.
        EpisodeGuide lost=new EpisodeGuide(record(1,"Lost","Tabula Rasa","Walkabout","White Rabbit"),"Lost","");
        expect(lost,1,2,"title","Lost");
        expect(lost,1,2,"same","Lost - Tabula Rasa");
        expect(lost,1,2,"S1E3","Lost: Walkabout");
        EpisodeGuide day=new EpisodeGuide(record(1,"12:00 a.m.-1:00 a.m.","1:00 a.m.-2:00 a.m.","2:00 a.m.-3:00 a.m."),"24","");
        expect(day,1,2,"same","24 S1E2");
        expect(day,1,2,"S1E3","24 - 2:00 a.m.-3:00 a.m.");
        // Generic names carry no information, so only numbers count.
        EpisodeGuide plain=new EpisodeGuide(record(1,"Episode 1","Episode 2","Episode 3")+record(2,"Episode 1","Episode 2","Episode 3"),"Sherlock","");
        expect(plain,2,2,"same","Sherlock Season 2 Episode 2");
        expect(plain,2,2,"S2E3","Sherlock Episode 3");
        expect(plain,2,2,"S1E2","Sherlock S1E2");
        expect(plain,2,2,"title","Sherlock");
        // Renamed titles, accents, other scripts and symbols.
        EpisodeGuide anime=new EpisodeGuide(record(1,"残酷","その日","解散式の夜")+record(2,"獣の巨人","ただいま"),"My anime","進撃の巨人");
        expect(anime,1,2,"same","進撃の巨人 | その日");
        expect(anime,1,2,"S2E1","進撃の巨人 | 獣の巨人");
        expect(anime,1,2,"title","進撃の巨人");
        EpisodeGuide symbols=new EpisodeGuide(record(1,"Rock & Roll","Déjà Vu","#Selfie","Über-Fan","What?!"),"Café","");
        expect(symbols,1,1,"same","Cafe - Rock and Roll");
        expect(symbols,1,1,"S1E2","Café - Deja Vu");
        expect(symbols,1,2,"S1E4","cafe | uber fan");
        // No episode names yet, only counts.
        EpisodeGuide bare=new EpisodeGuide(record(1,"","","","")+record(2,"","",""),"New Show","");
        expect(bare,1,2,"same","New Show S1E2");
        expect(bare,1,2,"S2E3","New Show S2E3");
        expect(bare,1,2,"title","New Show");
        expect(bare,1,2,"title","New Show S2E4");
        // Missing or broken data is quiet.
        for(String data:new String[]{null,"","x","1","\u001e\u001e","a\u001fb\u001e","1\u001f"}){
            expect(new EpisodeGuide(data,null,null),1,1,"none","Anything at all");
            new EpisodeGuide(data,"Show","").check(new String[]{"Show S1E1"},1,1);
        }
        expect(bad,9,9,"S5E14","Ozymandias");
        assert bad.count(2)==13&&bad.count(4)==0&&bad.name(2,8).equals("Better Call Saul")&&bad.name(2,99).isEmpty();

        // A very long series: every episode must be found, quickly, from the far end.
        StringBuilder long1=new StringBuilder();
        for(int s=1;s<=30;s++){String[] t=new String[80];for(int i=0;i<80;i++)t[i]="Adventure number "+(char)('a'+s%26)+(char)('a'+i%26)+(char)('a'+i/26)+" "+s;long1.append(record(s,t));}
        EpisodeGuide big=new EpisodeGuide(long1.toString(),"Long Runner","");
        for(int s=1;s<=30;s+=7)for(int n=1;n<=80;n+=13){String name=big.name(s,n);expect(big,30,80,"S"+s+"E"+n,"Long Runner - "+name);}
        long start=System.nanoTime();for(int i=0;i<200;i++)big.check(new String[]{"Long Runner, nothing to see","MyStream"},15,40);
        System.out.println((wrong==0?"PASS ":"FAIL "+wrong+" of ")+ran+" episode detection cases, "+(System.nanoTime()-start)/200000+" us for 2,400 titles");
        if(wrong>0)System.exit(1);
    }
}
