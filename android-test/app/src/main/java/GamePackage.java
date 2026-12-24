package tv.cove.home;

/**
 * The Cove games offered in the Games tab. Each is a separate app with its own releases and signing key.
 * To add one, add an entry to ALL, its banner to res/drawable-nodpi and its package to the manifest queries.
 */
final class GamePackage {
    static final GamePackage[] ALL={
        new GamePackage("io.github.mimmick.boostline","Boostline","game-v",
            "f7dd0ae341fbd3bc7b34871061f0b665866dd15b856e8f4d59070837dba14eac",R.drawable.boostline_banner),
        new GamePackage("io.github.mimmick.driftline","Driftline","driftline-v",
            "5ae45e94dca05db092f454ddae674f4de2fd6d001a336d1995e4193b2afe589a",R.drawable.driftline_banner)
    };
    /** Release files are named NAME-version-ABI.apk, under tags that start with the prefix. */
    final String id,name,prefix,cert;
    final int banner;
    private GamePackage(String id,String name,String prefix,String cert,int banner){
        this.id=id;this.name=name;this.prefix=prefix;this.cert=cert;this.banner=banner;
    }
    static GamePackage find(String id){
        for(GamePackage game:ALL)if(game.id.equals(id))return game;
        return null;
    }
}
