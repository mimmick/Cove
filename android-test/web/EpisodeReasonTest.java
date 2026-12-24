package tv.cove.browser;

import java.util.*;

class EpisodeReasonTest {
    private static final Set<String> seen=new HashSet<>();
    private static void is(EpisodeReason r,int level,String text){
        assert r.level==level&&r.text.equals(text):r.level+" "+r.text;
        assert text.length()<=40:"Too long to read at a glance: "+text;
        seen.add(text);
    }
    private static EpisodeGuide guide(){
        return new EpisodeGuide("1\u001fPilot\u001fCat's in the Bag...\u001f...And the Bag's in the River\u001e2\u001fSeven Thirty-Seven\u001fGrilled\u001fBit by a Dead Bee","Breaking Bad","");
    }
    private static EpisodeReason title(String... texts){
        EpisodeGuide g=guide();assert g.check(texts,1,1)==EpisodeGuide.OTHER;return EpisodeReason.found(g);
    }
    private static EpisodeReason clue(String... clues){
        EpisodeGuide g=guide();assert g.judge(new String[]{"","","",""},Arrays.asList(clues),1,1)==EpisodeGuide.OTHER;return EpisodeReason.found(g);
    }
    private static int cause(EpisodeChange x,long at){assert "".equals(x.take(at));return x.cause;}
    private static EpisodeChange at(){EpisodeChange x=new EpisodeChange();x.start(1,1);return x;}
    public static void main(String[] args){
        is(title("Breaking Bad S1 E2 Cat's in the Bag"),EpisodeReason.MATCH,"Video title matches the name and number");
        is(title("","","Cat's in the Bag"),EpisodeReason.MATCH,"Page title matches the episode name");
        is(title("","Breaking.Bad.S02E03.mkv"),EpisodeReason.MATCH,"File name says S2 E3");
        is(title("Breaking Bad S2 E1 Cat's in the Bag"),EpisodeReason.GUESS,"Name matches, but the page says S2 E1");
        is(title("","","Breaking Bad Episode 3"),EpisodeReason.GUESS,"Page says episode 3, but no season");
        is(clue("aSeason 1 Episode 3"),EpisodeReason.MATCH,"Web address says S1 E3");
        is(clue("ASeason 1 Episode 3"),EpisodeReason.MATCH,"S1 E3 is selected on the page");
        is(clue("bCat's in the Bag"),EpisodeReason.MATCH,"Page heading matches the episode name");
        // The reason belongs to the answer that was used, even after weaker texts.
        is(title("Breaking Bad","","Breaking Bad S1 E3"),EpisodeReason.MATCH,"Page title says S1 E3");
        EpisodeGuide same=guide();
        assert same.judge(new String[]{""},Arrays.asList("ASeason 1 Episode 1","aSeason 1 Episode 3"),1,1)==EpisodeGuide.SAME;

        EpisodeChange x=at();x.position(1150,1200,0);x.position(0,1200,400);
        is(EpisodeReason.began(cause(x,400)),EpisodeReason.GUESS,"The video ended and started over");
        x=at();x.position(1150,1200,0);x.moved();x.position(0,1200,400);
        is(EpisodeReason.began(cause(x,400)),EpisodeReason.GUESS,"New page after the last one was ending");
        x=at();x.resumedLate();x.moved();x.position(0,1200,400);
        is(EpisodeReason.began(cause(x,400)),EpisodeReason.GUESS,"You were near the end last time");
        // Moving before the end does not count as a new page.
        x=at();x.moved();x.position(1150,1200,0);x.position(0,1200,400);assert cause(x,400)==EpisodeChange.AGAIN;
        x=at();x.title("S1 E2","A",10);assert "S1 E2".equals(x.take(10))&&x.cause==EpisodeChange.NAMED;

        is(EpisodeReason.titled("S1 E2"),EpisodeReason.MATCH,"Title says S1 E2");
        ShelfList shelf=new ShelfList("7\tBetter Call Saul\t1\t1\t1:10\n9\tEl Camino\t0\t0\t");
        assert shelf.named("Breaking Bad","","","Better Call Saul S1 E1","")==0&&shelf.from==2;
        is(EpisodeReason.other("mfpl".charAt(shelf.from)),EpisodeReason.MATCH,"Page title names another show or movie");
        is(EpisodeReason.unnamed(),EpisodeReason.UNSURE,"No matching title on this page");
        is(EpisodeReason.unplaced(false),EpisodeReason.UNSURE,"Show found, but not the episode");
        is(EpisodeReason.unplaced(true),EpisodeReason.UNSURE,"You confirmed the show, not the episode");
        System.out.println("PASS "+seen.size()+" episode question reasons");
    }
}
