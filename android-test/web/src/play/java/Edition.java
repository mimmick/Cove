package tv.cove.browser;

/** The Google Play version: Android's own web engine, a built-in ad blocker, no homepage of its own and updates from Google Play. */
final class Edition {
    static final String NAME="Google Play version",HOME="",HOME_NAME="",BLOCKER="Ad blocker";
    static Engine engine(BrowserActivity a){return new WebViewEngine(a);}
}
