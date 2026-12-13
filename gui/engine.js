// A JavaScript port of src/grammar.cpp (CNF conversion + CYK).
// Symbols are strings, so new variables are never limited to A-Z: after the unused
// capitals run out, new variables are named X1, X2, ...
// A right-hand side is stored as its symbols joined by spaces; "" is epsilon.
const keyOf = syms => syms.join(' ');
const symsOf = key => (key === '' ? [] : key.split(' '));

function newGrammar(start) {
  return { start, variables: new Set([start]), terminals: new Set(), rules: new Map(), order: [], freshCount: 0 };
}

function cloneGrammar(g) {
  return {
    start: g.start,
    variables: new Set(g.variables),
    terminals: new Set(g.terminals),
    rules: new Map([...g.rules].map(([lhs, set]) => [lhs, new Set(set)])),
    order: [...g.order],
    freshCount: g.freshCount,
  };
}

function alts(g, v) {
  let set = g.rules.get(v);
  if (!set) {
    set = new Set();
    g.rules.set(v, set);
    if (!g.order.includes(v)) g.order.push(v);
  }
  return set;
}

function freshVariable(g) {
  for (let c = 65; c <= 90; c++) {
    const v = String.fromCharCode(c);
    if (!g.variables.has(v)) { g.variables.add(v); g.order.push(v); return v; }
  }
  let v;
  do { v = 'X' + (++g.freshCount); } while (g.variables.has(v));
  g.variables.add(v);
  g.order.push(v);
  return v;
}

// rows: [{lhs, rhs}] as typed. Incomplete and duplicate rows are skipped and reported.
function parseRows(rows) {
  const skipped = new Map();
  const seen = new Set();
  const valid = [];
  rows.forEach((row, i) => {
    const lhs = row.lhs.trim(), rhs = row.rhs.trim();
    if (!lhs && !rhs) return;
    if (!/^[A-Z]$/.test(lhs)) { skipped.set(i, lhs ? 'The left side must be one capital letter.' : 'Add a variable on the left. This rule is skipped for now.'); return; }
    if (!rhs) { skipped.set(i, 'Add a right side, or ε for the empty string. This rule is skipped for now.'); return; }
    if (rhs !== 'ε' && !/^[A-Za-z]+$/.test(rhs)) { skipped.set(i, 'Use letters only, or ε on its own.'); return; }
    const syms = rhs === 'ε' ? [] : [...rhs];
    const id = lhs + '→' + keyOf(syms);
    if (seen.has(id)) { skipped.set(i, 'This rule is already listed, so it is skipped.'); return; }
    seen.add(id);
    valid.push([lhs, syms]);
  });
  if (!valid.length) return { skipped, grammar: null, noRules: [] };

  const g = newGrammar(valid[0][0]);
  for (const [lhs, syms] of valid) {
    g.variables.add(lhs);
    alts(g, lhs).add(keyOf(syms));
  }
  for (const [, syms] of valid)
    for (const s of syms) (/[A-Z]/.test(s) ? g.variables : g.terminals).add(s);
  const noRules = [...g.variables].filter(v => !g.rules.has(v));
  return { skipped, grammar: g, noRules };
}

function addStartVariable(g) {
  const s0 = freshVariable(g);
  alts(g, s0).add(g.start);
  // Show the new start variable first
  g.order = [s0, ...g.order.filter(v => v !== s0)];
  g.start = s0;
}

const MAX_NULLABLE_IN_RULE = 16;

function eliminateEpsilonRules(g) {
  const nullable = new Set();
  while (true) {
    let changed = false;
    for (const [lhs, set] of g.rules)
      if (lhs !== g.start && set.delete('')) { changed = true; nullable.add(lhs); }
    if (!changed) break;

    const additions = new Map();
    for (const [lhs, set] of g.rules) {
      for (const key of set) {
        const syms = symsOf(key);
        const count = syms.filter(s => nullable.has(s)).length;
        if (count === 0) continue;
        if (count > MAX_NULLABLE_IN_RULE)
          throw new Error(`The rule ${lhs} → ${syms.join('')} has too many nullable variables to expand.`);
        const combos = new Set();
        (function rec(i, cur) {
          if (i === syms.length) { const k = keyOf(cur); if (k !== key) combos.add(k); return; }
          cur.push(syms[i]); rec(i + 1, cur); cur.pop();          // keep this symbol
          if (nullable.has(syms[i])) rec(i + 1, cur);            // or drop it if it is nullable
        })(0, []);
        if (nullable.has(lhs)) combos.delete('');
        if (!additions.has(lhs)) additions.set(lhs, new Set());
        combos.forEach(c => additions.get(lhs).add(c));
      }
    }
    for (const [lhs, set] of additions) set.forEach(k => alts(g, lhs).add(k));
  }
}

function eliminateUnitRules(g) {
  const removedUnits = new Map();
  while (true) {
    const toRemove = new Map();
    let changed = false;
    for (const [lhs, set] of g.rules)
      for (const key of set) {
        const syms = symsOf(key);
        if (syms.length === 1 && g.variables.has(syms[0])) {
          changed = true;
          if (!toRemove.has(lhs)) toRemove.set(lhs, new Set());
          toRemove.get(lhs).add(syms[0]);
        }
      }
    if (!changed) break;

    const toAdd = new Map();
    for (const [lhs, targets] of toRemove)
      for (const b of targets) {
        if (b === lhs) continue;
        if (!toAdd.has(lhs)) toAdd.set(lhs, new Set());
        for (const k of alts(g, b)) toAdd.get(lhs).add(k);
      }
    for (const [lhs, targets] of toRemove)
      for (const b of targets) g.rules.get(lhs).delete(b);
    for (const [lhs, targets] of toRemove) {
      if (!removedUnits.has(lhs)) removedUnits.set(lhs, new Set());
      targets.forEach(t => removedUnits.get(lhs).add(t));
    }
    for (const [lhs, removed] of removedUnits) {
      const add = toAdd.get(lhs);
      if (add) removed.forEach(b => add.delete(b));
    }
    for (const [lhs, set] of toAdd) set.forEach(k => alts(g, lhs).add(k));
  }
}

function breakLongRules(g) {
  const termVar = new Map();    // terminal -> variable that derives only it
  const suffixVar = new Map();  // rule ending -> chain variable that derives exactly it
  const longRules = [];
  for (const [lhs, set] of g.rules)
    for (const key of set) if (symsOf(key).length >= 2) longRules.push([lhs, key]);

  for (const [lhs, key] of longRules) {
    const cleaned = symsOf(key).map(s => {
      if (!g.terminals.has(s)) return s;
      if (!termVar.has(s)) { const u = freshVariable(g); termVar.set(s, u); alts(g, u).add(s); }
      return termVar.get(s);
    });
    g.rules.get(lhs).delete(key);

    let cur = lhs, i = 0, reused = false;
    while (cleaned.length - i > 2) {
      const suffix = keyOf(cleaned.slice(i + 1));
      if (suffixVar.has(suffix)) {
        alts(g, cur).add(keyOf([cleaned[i], suffixVar.get(suffix)]));
        reused = true;
        break;
      }
      const v = freshVariable(g);
      suffixVar.set(suffix, v);
      alts(g, cur).add(keyOf([cleaned[i], v]));
      cur = v;
      i++;
    }
    if (!reused) alts(g, cur).add(keyOf(cleaned.slice(i)));
  }
}

function toCNF(original) {
  const g = cloneGrammar(original);
  const steps = [];
  addStartVariable(g);
  steps.push({ title: '1. Add a new start variable', grammar: cloneGrammar(g) });
  eliminateEpsilonRules(g);
  steps.push({ title: '2. Remove ε-rules', grammar: cloneGrammar(g) });
  eliminateUnitRules(g);
  steps.push({ title: '3. Remove unit rules', grammar: cloneGrammar(g) });
  breakLongRules(g);
  return { steps, cnf: g };
}

function cyk(g, w) {
  const n = w.length;
  if (n === 0) return { table: [], accepted: (g.rules.get(g.start) || new Set()).has('') };
  const table = Array.from({ length: n }, () => Array.from({ length: n }, () => new Set()));
  const unit = [], binary = [];
  for (const [lhs, set] of g.rules)
    for (const key of set) {
      const s = symsOf(key);
      if (s.length === 1) unit.push([lhs, s[0]]);
      else if (s.length === 2) binary.push([lhs, s[0], s[1]]);
    }
  for (let i = 0; i < n; i++)
    for (const [a, t] of unit) if (t === w[i]) table[i][i].add(a);
  for (let len = 2; len <= n; len++)
    for (let i = 0; i <= n - len; i++) {
      const j = i + len - 1;
      for (let k = i; k < j; k++)
        for (const [a, b, c] of binary)
          if (table[i][k].has(b) && table[k + 1][j].has(c)) table[i][j].add(a);
    }
  return { table, accepted: table[0][n - 1].has(g.start) };
}

// Start variable first, then the order variables first appeared in
function displayOrder(g) {
  const out = [g.start];
  for (const v of g.order) if (v !== g.start && g.rules.has(v)) out.push(v);
  for (const v of g.rules.keys()) if (!out.includes(v)) out.push(v);
  return out;
}

// The grammar travels between the pages in the URL: ?r=S:aSb&r=S:ε&w=aabb
function rowsToQuery(rows, w) {
  const p = new URLSearchParams();
  rows.forEach(r => p.append('r', r.lhs + ':' + r.rhs));
  p.set('w', w);
  return p.toString();
}
function queryToRows(search) {
  const p = new URLSearchParams(search);
  const rows = p.getAll('r').map(s => {
    const i = s.indexOf(':');
    return i < 0 ? { lhs: '', rhs: s } : { lhs: s.slice(0, i), rhs: s.slice(i + 1) };
  });
  return { rows, w: p.get('w') || '', hasGrammar: p.has('r') };
}
