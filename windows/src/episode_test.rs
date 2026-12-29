use super::*;
fn record(s: i64, titles: &[&str]) -> String { format!("{s}\u{1f}{}\u{1e}", titles.join("\u{1f}")) }
fn guide(records: &[String], show: &str, original: &str) -> Guide { Guide::new(&records.concat(), show, original) }
fn expect(g: &mut Guide, s: i64, n: i64, want: &str, texts: &[&str]) {
    let got = match g.check(texts, s, n) {
        Found::Nothing => "none".to_owned(),
        Found::Title => "title".to_owned(),
        Found::Same => "same".to_owned(),
        Found::Other => format!("S{}E{}", g.other.season, g.other.episode),
    };
    assert_eq!(got, want, "S{s} E{n} {texts:?}");
}
/// The cases of EpisodeGuideTest.java.
#[test]
#[rustfmt::skip]
fn guide_cases() {
let mut six = [""; 16];
six[0] = "Live Free or Die";
six[13] = "Ozymandias";
six[15] = "Felina";
        let mut bad = guide(&[
            record(1, &["Pilot","Cat's in the Bag...","...And the Bag's in the River","Cancer Man","Gray Matter","Crazy Handful of Nothin'","A No-Rough-Stuff-Type Deal"]), record(2, &["Seven Thirty-Seven","Grilled","Bit by a Dead Bee","Down","Breakage","Peekaboo","Negro y Azul","Better Call Saul","4 Days Out","Over","Mandala","Phoenix","ABQ"]), record(3, &["No Más","Caballo sin Nombre","I.F.T.","Green Light","Más","Sunset","One Minute","I See You","Kafkaesque","Fly","Abiquiu","Half Measures","Full Measure"]), record(5, &six)], "Breaking Bad", "");
        // Expected episode by title.
        expect(&mut bad, 1, 2, "same", &["Watch Breaking Bad Cat's in the Bag... Online Free"]);
        expect(&mut bad, 1, 2, "same", &["Cats in the Bag"]);
        expect(&mut bad, 1, 2, "same", &["CAT’S IN THE BAG…"]);
        expect(&mut bad, 1, 2, "same", &["breaking_bad.1x02.cats_in_the_bag.720p.mkv"]);
        expect(&mut bad, 1, 1, "same", &["Breaking Bad - Pilot"]);
        expect(&mut bad, 1, 1, "same", &["Pilot | Breaking Bad | Netflix"]);
        expect(&mut bad, 1, 1, "same", &["Breaking Bad S1E1 Pilot Online Free HD"]);
        expect(&mut bad, 3, 1, "same", &["No Mas"]);
        expect(&mut bad, 3, 1, "same", &["Breaking Bad: No Más"]);
        expect(&mut bad, 2, 9, "same", &["4 Days Out"]);
        expect(&mut bad, 3, 3, "same", &["Breaking Bad: I.F.T."]);
        // Expected episode by number.
        for t in ["Breaking Bad S01E02","Breaking Bad s1 e2","Breaking Bad Season 1 Episode 2","Breaking Bad 1x02","Season 1, Ep. 2","Breaking Bad - Season 1 | Episode 2","Breaking Bad Episode 2","Breaking.Bad.S01E02.1080p.WEB.mp4","Season 1 · Episode 2","S1:E2"] { expect(&mut bad, 1, 2, "same", &[t]); }
        // A different numbering on the site does not matter when the title is right.
        expect(&mut bad, 2, 1, "same", &["Breaking Bad S1E8 Seven Thirty-Seven"]);
        // One source is right, the others are silent or unhelpful.
        expect(&mut bad, 1, 2, "same", &["Now Playing","","Breaking Bad","Cat's in the Bag"]);
        expect(&mut bad, 1, 2, "same", &["","","S1E2"]);
        // Neighbours.
        expect(&mut bad, 1, 2, "S1E3", &["Breaking Bad - ...And the Bag's in the River"]);
        expect(&mut bad, 1, 3, "S1E2", &["Breaking Bad - Cat's in the Bag"]);
        expect(&mut bad, 1, 1, "S1E7", &["A No-Rough-Stuff-Type Deal"]);
        expect(&mut bad, 1, 7, "S1E1", &["Breaking Bad | Pilot"]);
        // Other seasons.
        expect(&mut bad, 1, 2, "S2E8", &["Better Call Saul - Breaking Bad"]);
        expect(&mut bad, 1, 2, "S5E14", &["Ozymandias"]);
        expect(&mut bad, 5, 14, "S1E4", &["Watch Cancer Man free"]);
        expect(&mut bad, 3, 1, "S5E1", &["Live Free or Die"]);
        expect(&mut bad, 1, 2, "S2E5", &["Breaking Bad Season 2 Episode 5"]);
        expect(&mut bad, 1, 2, "S1E6", &["Breaking Bad Episode 6"]);
        // Numbers that do not exist are not trusted.
        expect(&mut bad, 1, 2, "title", &["Breaking Bad S9E9"]);
        expect(&mut bad, 1, 2, "none", &["S4E1"]);
        expect(&mut bad, 1, 2, "title", &["Breaking Bad Episode 62"]);
        // Nothing useful.
        expect(&mut bad, 1, 2, "none", &["MyStream Player","","Loading..."]);
        expect(&mut bad, 1, 2, "none", &[]);
        expect(&mut bad, 1, 2, "none", &["Severance S9E1"]);
        expect(&mut bad, 1, 2, "title", &["Watch Breaking Bad Online Free"]);
        expect(&mut bad, 1, 2, "title", &["breaking bad (2008) 1080p"]);
        // Everyday words must not pass for short titles such as Down, Over, Fly, Grilled or Más.
        expect(&mut bad, 1, 2, "none", &["Sit Down and Watch"]);
        expect(&mut bad, 1, 2, "none", &["The Night Is Over Now"]);
        expect(&mut bad, 1, 2, "none", &["Fly Me to the Moon"]);
        expect(&mut bad, 1, 2, "none", &["Downloads"]);
        expect(&mut bad, 1, 2, "S2E4", &["Breaking Bad | Down"]);
        expect(&mut bad, 1, 2, "S3E10", &["Breaking Bad: Fly"]);
        expect(&mut bad, 1, 2, "none", &["Felinas"]);
        // The first source that knows wins, but the expected episode always wins.
        expect(&mut bad, 1, 2, "S5E16", &["Felina","Better Call Saul"]);
        expect(&mut bad, 1, 2, "same", &["Felina","Cat's in the Bag"]);

        // Repeated and overlapping titles.
        let mut storm = guide(&[
            record(1, &["Arrival","The Storm","The Storm, Part Two","Homecoming","Arrival"]), record(2, &["Shadows","Homecoming","Beneath","The Return"]), record(3, &["Night One","Homecoming","Homecoming","The Storm"])], "Harbor", "");
        expect(&mut storm, 1, 2, "same", &["Harbor - The Storm"]);
        expect(&mut storm, 1, 2, "S1E3", &["Harbor - The Storm, Part Two"]);
        expect(&mut storm, 1, 3, "same", &["Harbor - The Storm Part Two"]);
        expect(&mut storm, 1, 3, "S1E2", &["Harbor - The Storm"]);
        expect(&mut storm, 1, 2, "S1E4", &["Harbor - Homecoming"]);
        expect(&mut storm, 2, 1, "S2E2", &["Harbor - Homecoming"]);
        expect(&mut storm, 3, 4, "S3E3", &["Harbor - Homecoming"]);
        expect(&mut storm, 1, 3, "S1E5", &["Harbor | Arrival"]);
        expect(&mut storm, 1, 4, "S1E5", &["Harbor | Arrival"]);
        expect(&mut storm, 1, 2, "S1E1", &["Harbor | Arrival"]);
        expect(&mut storm, 2, 4, "S3E4", &["Harbor | The Storm"]);

        // An episode named like the show, and a show whose name is an everyday word or a number.
        let mut lost = guide(&[record(1, &["Lost","Tabula Rasa","Walkabout","White Rabbit"])], "Lost", "");
        expect(&mut lost, 1, 2, "title", &["Lost"]);
        expect(&mut lost, 1, 2, "same", &["Lost - Tabula Rasa"]);
        expect(&mut lost, 1, 2, "S1E3", &["Lost: Walkabout"]);
        let mut day = guide(&[record(1, &["12:00 a.m.-1:00 a.m.","1:00 a.m.-2:00 a.m.","2:00 a.m.-3:00 a.m."])], "24", "");
        expect(&mut day, 1, 2, "same", &["24 S1E2"]);
        expect(&mut day, 1, 2, "S1E3", &["24 - 2:00 a.m.-3:00 a.m."]);
        // Generic names carry no information, so only numbers count.
        let mut plain = guide(&[record(1, &["Episode 1","Episode 2","Episode 3"]), record(2, &["Episode 1","Episode 2","Episode 3"])], "Sherlock", "");
        expect(&mut plain, 2, 2, "same", &["Sherlock Season 2 Episode 2"]);
        expect(&mut plain, 2, 2, "S2E3", &["Sherlock Episode 3"]);
        expect(&mut plain, 2, 2, "S1E2", &["Sherlock S1E2"]);
        expect(&mut plain, 2, 2, "title", &["Sherlock"]);
        // Renamed titles, accents, other scripts and symbols.
        let mut anime = guide(&[record(1, &["残酷","その日","解散式の夜"]), record(2, &["獣の巨人","ただいま"])], "My anime", "進撃の巨人");
        expect(&mut anime, 1, 2, "same", &["進撃の巨人 | その日"]);
        expect(&mut anime, 1, 2, "S2E1", &["進撃の巨人 | 獣の巨人"]);
        expect(&mut anime, 1, 2, "title", &["進撃の巨人"]);
        let mut symbols = guide(&[record(1, &["Rock & Roll","Déjà Vu","#Selfie","Über-Fan","What?!"])], "Café", "");
        expect(&mut symbols, 1, 1, "same", &["Cafe - Rock and Roll"]);
        expect(&mut symbols, 1, 1, "S1E2", &["Café - Deja Vu"]);
        expect(&mut symbols, 1, 2, "S1E4", &["cafe | uber fan"]);
        // No episode names yet, only counts.
        let mut bare = guide(&[record(1, &["","","",""]), record(2, &["","",""])], "New Show", "");
        expect(&mut bare, 1, 2, "same", &["New Show S1E2"]);
        expect(&mut bare, 1, 2, "S2E3", &["New Show S2E3"]);
        expect(&mut bare, 1, 2, "title", &["New Show"]);
        expect(&mut bare, 1, 2, "title", &["New Show S2E4"]);
        
    for data in ["", "x", "1", "\u{1e}\u{1e}", "a\u{1f}b\u{1e}", "1\u{1f}"] {
        expect(&mut Guide::new(data, "", ""), 1, 1, "none", &["Anything at all"]);
        Guide::new(data, "Show", "").check(&["Show S1E1"], 1, 1);
    }
    expect(&mut bad, 9, 9, "S5E14", &["Ozymandias"]);
    assert!(bad.count(2) == 13 && bad.count(4) == 0 && bad.name(2, 8) == "Better Call Saul" && bad.name(2, 99).is_empty());
}
#[test]
fn labels() {
    assert_eq!(label(&["Lost.S02E04.mp4"]), Label::At(2, 4));
    assert_eq!(label(&["Season 2 Episode 7"]), Label::At(2, 7));
    assert_eq!(label(&["Video"]), Label::Nothing);
    assert_eq!(label(&["S1E2", "2x3"]), Label::Uncertain);
    assert_eq!(suggestion("Watch Test Show Season 2 Episode 3 - Site"), "Test Show");
    assert_eq!(mark("a", "b", "c", "https://x.y/show/season-1/episode-2?x"), mark("a", "b", "c", "https://x.y/show/season-1/episode-3"));
}
fn at() -> Change { let mut x = Change::default(); x.start(1, 1); x }
#[test]
fn changes() {
    let mut x = Change::default();
    x.start(1, 2);
    x.title(Some((1, 2)), "A", 0);
    assert_eq!(x.take(0), None);
    x.title(Some((1, 5)), "B", 100);
    assert_eq!(x.take(100), Some(Some((1, 5))));
    assert_eq!(x.take(101), None);
    x.title(Some((1, 6)), "C", 200);
    assert_eq!(x.take(200), Some(Some((1, 6))));
    let mut c = Change::default();
    c.title(Some((1, 2)), "A", 0);
    c.title(Some((1, 2)), "A", 30_000);
    assert_eq!(c.take(30_000), None);
    c.title(Some((1, 3)), "B", 60_000);
    assert_eq!(c.take(60_000), Some(Some((1, 3))));
    assert_eq!(c.take(61_000), None);
    c.title(Some((2, 1)), "C", 140_000);
    assert_eq!(c.take(140_000), Some(Some((2, 1))));
    c.position(1100.0, 1200.0, 300_000);
    c.position(0.0, 1200.0, 301_000);
    assert_eq!(c.take(301_000), None);
    c.title(None, "Another title", 302_000);
    assert_eq!(c.take(302_000), Some(None));
    assert_eq!(c.take(400_000), None);
}
#[test]
fn reasons() {
    let bad = || Guide::new("1\u{1f}Pilot\u{1f}Cat's in the Bag...\u{1f}...And the Bag's in the River\u{1e}2\u{1f}Seven Thirty-Seven\u{1f}Grilled\u{1f}Bit by a Dead Bee", "Breaking Bad", "");
    let title = |texts: &[&str], level, words: &str| {
        let mut g = bad();
        assert_eq!(g.check(texts, 1, 1), Found::Other);
        assert_eq!(Reason::found(&g.other), Reason::new(level, words));
    };
    title(&["Breaking Bad S1 E2 Cat's in the Bag"], 0, "Video title matches the name and number");
    title(&["", "", "Cat's in the Bag"], 0, "Page title matches the episode name");
    title(&["", "Breaking.Bad.S02E03.mkv"], 0, "File name says S2 E3");
    title(&["Breaking Bad S2 E1 Cat's in the Bag"], 1, "Name matches, but the page says S2 E1");
    title(&["", "", "Breaking Bad Episode 3"], 1, "Page says episode 3, but no season");
    title(&["Breaking Bad", "", "Breaking Bad S1 E3"], 0, "Page title says S1 E3");
    let clue = |clue: &str, words: &str| {
        let mut g = bad();
        assert_eq!(g.judge(&["", ""], &[clue.into()], 1, 1), Found::Other);
        assert_eq!(Reason::found(&g.other).text, words);
    };
    clue("aSeason 1 Episode 3", "Web address says S1 E3");
    clue("ASeason 1 Episode 3", "S1 E3 is selected on the page");
    clue("bCat's in the Bag", "Page heading matches the episode name");
    assert_eq!(bad().judge(&[""], &["ASeason 1 Episode 1".into(), "aSeason 1 Episode 3".into()], 1, 1), Found::Same);
    let cause = |f: &dyn Fn(&mut Change), want| {
        let mut x = at();
        f(&mut x);
        x.position(0.0, 1200.0, 400);
        assert_eq!(x.take(400), Some(None));
        assert_eq!(x.cause, want);
    };
    cause(&|x| x.position(1150.0, 1200.0, 0), Cause::Again);
    cause(&|x| { x.position(1150.0, 1200.0, 0); x.moved() }, Cause::Moved);
    cause(&|x| { x.resumed_late(); x.moved() }, Cause::Left);
    cause(&|x| { x.moved(); x.position(1150.0, 1200.0, 0) }, Cause::Again);
    let shelf = Shelf::new("7\tBetter Call Saul\t1\t1\t1:10\n9\tEl Camino\t0\t0\t");
    assert_eq!(shelf.named("Breaking Bad", &["", "", "Better Call Saul S1 E1", ""]), Some((0, 2)));
    assert_eq!(shelf.named("Breaking Bad", &["Breaking Bad - Better Call Saul"]), None);
    assert_eq!(shelf.json()[0]["counts"]["1"], 10);
}
