// Cross-checks the C++ rules against cascade/rules.js on random games: node dev/verify.js <engine>
const { Cascade } = require('../cascade/rules'); const { execFileSync } = require('child_process');
const g = new Cascade(); let inp = ''; const want = []; 
for (let s = 0; s < 400; s++) { let st = g.initialState(s), n = 0; while (!g.isTerminal(st)) { const mv = g.legalMoves(st); const m = mv[Math.random() * mv.length | 0]; inp += `move ${g.moveToString(m)}\n`; if (n === 0) inp = inp.replace(/move [^\n]*\n$/, `start ${s}\nmove ${g.moveToString(m)}\n`), want.push(g.toCSN(st)); st = g.play(st, m); n++; want.push(g.isTerminal(st) ? 'over ' + 2 * g.margin(st) : g.toCSN(st)); } }
const got = execFileSync(process.argv[2], { input: inp, maxBuffer: 1 << 30 }).toString().trim().split('\n').map((x) => x.slice(2));
let bad = 0; want.forEach((w, i) => { if (w !== got[i]) { if (!bad++) console.log(i, w, got[i]); } }); console.log(`${want.length} positions, ${bad} mismatches`);
