package tv.cove.browser;

// Why an episode question appeared: one short line, large enough to read across a room.
final class EpisodeReason {
    /** How sure Cove is. It sets the colour of the line. */
    static final int MATCH=0,GUESS=1,UNSURE=2;
    final int level;
    final String text;
    private EpisodeReason(int level,String text){this.level=level;this.text=text;}
    /** m f p l are the player's own titles. a A b c are the labels read from the page. */
    static String place(char spot){
        switch(spot){
            case 'm':return "Video title";
            case 'f':return "File name";
            case 'l':return "Album name";
            case 'a':return "Web address";
            case 'A':return "Selected episode";
            case 'b':return "Page heading";
            default:return "Page title";
        }
    }
    /** The page named an episode. The guide holds what it found and where. */
    static EpisodeReason found(EpisodeGuide g){
        String where=place(g.spot);
        switch(g.clue){
            case EpisodeGuide.BOTH:return new EpisodeReason(MATCH,where+" matches the name and number");
            case EpisodeGuide.NAME:
                return g.clash.isEmpty()?new EpisodeReason(MATCH,where+" matches the episode name")
                    :new EpisodeReason(GUESS,"Name matches, but the page says "+g.clash);
            case EpisodeGuide.NUMBER:return new EpisodeReason(GUESS,"Page says episode "+g.episode+", but no season");
            default:{
                String code="S"+g.season+" E"+g.episode;
                return new EpisodeReason(MATCH,g.spot=='A'?code+" is selected on the page":where+" says "+code);
            }
        }
    }
    /** A number in the titles, for a show without an episode list. */
    static EpisodeReason titled(String code){return new EpisodeReason(MATCH,"Title says "+code);}
    /** Nothing named the episode, but a video that was nearly over began again. */
    static EpisodeReason began(int cause){
        return new EpisodeReason(GUESS,cause==EpisodeChange.LEFT?"You were near the end last time"
            :cause==EpisodeChange.MOVED?"New page after the last one was ending":"The video ended and started over");
    }
    static EpisodeReason other(char spot){return new EpisodeReason(MATCH,place(spot)+" names another show or movie");}
    static EpisodeReason unnamed(){return new EpisodeReason(UNSURE,"No matching title on this page");}
    static EpisodeReason unplaced(boolean known){
        return new EpisodeReason(UNSURE,known?"You confirmed the show, not the episode":"Show found, but not the episode");
    }
}
