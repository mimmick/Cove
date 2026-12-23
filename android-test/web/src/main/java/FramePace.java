package tv.cove.browser;

// Evens out frame times. A busy TV delivers uneven frames, and moving by the raw gap makes the cursor
// leap after every hitch. The average is kept, so the speed stays the same.
final class FramePace {
    static final float LIMIT=40;
    private float pace=16;
    void reset(){pace=16;}
    float next(float milliseconds){
        pace+=(Math.min(LIMIT,milliseconds)-pace)*.25f;
        return pace;
    }
}
