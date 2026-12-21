// Append-only. Saved designs use numeric color indices.
const spectrum=[
 ['Crimson',344],['Tangerine',24],['Honey',47],['Lemon',57],
 ['Lime',78],['Grass',112],['Jade',143],['Seafoam',172],
 ['Cyan',186],['Denim',208],['Cobalt',222],['Iris',244],
 ['Lavender',259],['Grape',282],['Fuchsia',308],['Bubblegum',332]
];
const spectrumNames=spectrum.map(x=>x[0]);
const spectrumInk=spectrum.map(([,h])=>'hsl('+h+',94%,74%)');
const spectrumRGB=spectrum.map(([,h])=>{
 const f=n=>{const k=(n+h/30)%12;return Math.round(255*(.29-.2*Math.max(-1,Math.min(k-3,9-k,1))))};
 return [f(0),f(8),f(4)].join(',')
});
