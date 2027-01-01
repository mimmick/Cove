import tempfile, os
from pathlib import Path
from steam_games import register, parse, entry, EMPTY, GAMES, ART, account
with tempfile.TemporaryDirectory() as root:
    home=Path(root)
    steam=home/'.local/share/Steam'
    cfg=steam/'userdata/42/config'
    cfg.mkdir(parents=True)
    assert account(home)==cfg
    (steam/'userdata/77/config').mkdir(parents=True)
    assert account(home) is None
    (steam/'config').mkdir()
    (steam/'config/loginusers.vdf').write_text('"76561197960265770" { "MostRecent" "1" }')
    assert account(home)==cfg
    games=home/'Games and Fun'
    games.mkdir()
    for g in GAMES:
        (games/g).touch(mode=0o755)
        for k in ART:(home/(g+'-'+k+'.png')).write_bytes(b'art')
    target=cfg/'shortcuts.vdf'
    before=EMPTY[:-2]+entry(5,3456789012,'Other',home/'Other','')+entry(7,3211234567,'Customized title',games/'Boostline','')+EMPTY[-2:]
    target.write_bytes(before)
    assert register(cfg,games,home,lambda:True)=='pending'
    assert target.read_bytes()==before
    grid=cfg/'grid'
    custom=grid/'3211234567p.jpg'
    custom.write_bytes(b'custom')
    assert register(cfg,games,home,lambda:False)=='added'
    after=target.read_bytes()
    assert after.startswith(before[:-2]) and (cfg/'shortcuts.vdf.cove-backup').read_bytes()==before
    rows=parse(after)
    assert len(rows)==3 and rows[b'8'][b'appname']==b'Driftline'
    assert custom.read_bytes()==b'custom' and len(list(grid.iterdir()))==10
    assert register(cfg,games,home,lambda:False)=='ready' and target.read_bytes()==after
    target.write_bytes(b'broken')
    try:register(cfg,games,home,lambda:False)
    except (IndexError,ValueError): pass
    else: raise AssertionError('invalid shortcut data accepted')
    assert target.read_bytes()==b'broken'
    target.unlink()
    assert register(cfg,games,home,lambda:False)=='added' and len(parse(target.read_bytes()))==2
    print('Steam registration passed')
