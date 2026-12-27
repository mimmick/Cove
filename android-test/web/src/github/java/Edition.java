package tv.cove.browser;

/** The GitHub version: Mozilla's engine, uBlock Origin and updates from the releases page. */
final class Edition {
    static final String NAME="GitHub version",HOME="https://fmhy.net/",HOME_NAME="FMHY",BLOCKER="uBlock";
    static Engine engine(BrowserActivity a){return new GeckoEngine(a);}
}
