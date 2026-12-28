'use strict';
// Play against an engine one move at a time, using the reference rules and the referee's engine runner.
//   node dev/play.js serve <engine cmd> [movetime]      (keep running in the background)
//   node dev/play.js new <seed> <w|b>   start a game; the letter is the human's colour
//   node dev/play.js show | move <m> [m2 ...] | try <m>
// `move` accepts one move. `try` shows the position after a move without playing it.
// The engine's evaluation is never shown to the human; it is only written to the game log.
const net = require('net'), fs = require('fs'); const SOCK = '/tmp/cascade-play.sock';
const { Cascade } = require('../cascade/rules'); const { EngineProcess } = require('../referee/match');
const [cmd, ...args] = process.argv.slice(2);
if (cmd !== 'serve') {
  const c = net.connect(SOCK); c.end([cmd, ...args].join(' ')); c.pipe(process.stdout);
} else {
  const g = new Cascade(); let st, me, eng, log, moves; const mt = Number(args[1] || 250);
  const gains = (s) => { const a = g.margin(s), sg = g.sideToMove(s) ? -1 : 1; return g.legalMoves(s).map((m) => [g.moveToString(m), sg * (g.margin(g.play(s, m)) - a)]); };
  // One-ply arithmetic only: legal moves grouped by their immediate change in the mover's margin.
  const list = (s, min) => { const by = {}; for (const [m, d] of gains(s)) if (d >= min) (by[d] ||= []).push(m); return Object.keys(by).map(Number).sort((a, b) => b - a).map((d) => `  ${d > 0 ? '+' : ''}${d}: ${by[d].join(' ')}`).join('\n'); };
  // Board, score, and for each side the moves that would gain 2 or more at once (one-ply arithmetic, no search).
  const view = (s) => {
    const [w, b] = g.scores(s), board = g.render(s).split('\n').slice(0, -1).join('\n'), m = (me ? -1 : 1) * g.margin(s);
    let o = `${board}\nply ${g.ply(s)}  me ${me ? b : w} (${s[me ? g.CAPB : g.CAPW]} cap)  engine ${me ? w : b} (${s[me ? g.CAPW : g.CAPB]} cap)  margin ${m}`;
    if (g.isTerminal(s)) return o + `\nGAME OVER: ${g.winner(s) === me ? 'I WIN' : 'ENGINE WINS'}`;
    const t = Int32Array.from(s); t[g.SIDE] ^= 1;
    const [mine, his] = g.sideToMove(s) === me ? [s, t] : [t, s];
    return o + `\n${g.sideToMove(s) === me ? 'I am' : 'engine is'} to move\nmy gains:\n${list(mine, 2)}\nengine threats:\n${list(his, 2)}`;
  };
  const engineMove = async () => {
    let out = '';
    while (!g.isTerminal(st) && g.sideToMove(st) !== me) {
      eng.send('position ' + g.toCSN(st)); eng.send('go movetime ' + mt);
      let info = ''; for (;;) { const l = await eng.nextLine(performance.now() + 10000); if (l === null) return 'ENGINE DIED'; if (l.startsWith('info')) info = l; if (l.startsWith('bestmove')) { const m = g.parseMove(l.split(' ')[1]); if (!g.isLegal(st, m)) return 'ENGINE ILLEGAL ' + l; out += `engine plays ${g.moveToString(m)}\n`; moves.push(g.moveToString(m)); fs.appendFileSync(log, `${g.ply(st)} engine ${g.moveToString(m)} ${info}\n`); st = g.play(st, m); break; } }
    }
    return out;
  };
  const handle = async (l) => {
    const [c, ...a] = l.trim().split(/\s+/);
    if (c === 'new') { if (eng) eng.quit(); eng = new EngineProcess({ cmd: args[0] }); await eng.handshake(); eng.send('newgame side=5 collapse=6 maxply=150 komi=0.5'); st = g.initialState(Number(a[0])); me = a[1] === 'b' ? 1 : 0; moves = []; log = `/tmp/play-${a[0]}-${a[1]}-${Date.now()}.log`; return await engineMove() + view(st); }
    if (c === 'show') return view(st);
    const m = g.parseMove(a[0]); if (!g.isLegal(st, m)) return 'illegal move ' + a[0];
    if (c === 'try') return view(g.play(st, m));
    if (c === 'move') { fs.appendFileSync(log, `${g.ply(st)} human ${a[0]}\n`); moves.push(g.moveToString(m)); st = g.play(st, m); const r = await engineMove(); if (g.isTerminal(st)) fs.appendFileSync(log, `RESULT winner ${g.winner(st) === me ? 'human' : 'engine'} ${g.scores(st).join('-')}\nMOVES ${moves.join(' ')}\n`); return r + view(st); }
    return 'unknown';
  };
  try { fs.unlinkSync(SOCK); } catch {}
  net.createServer({ allowHalfOpen: true }, (s) => { let d = ''; s.on('data', (x) => d += x); s.on('end', async () => { try { s.end(await handle(d) + '\n'); } catch (e) { s.end('error ' + e.stack + '\n'); } }); }).listen(SOCK);
}
