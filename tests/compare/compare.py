#!/usr/bin/env python3
"""Compare what the Mathomatic library solves and simplifies with other systems.

    compare.py solve PROBE [--sympy] [--old PROGRAM] [--only CATEGORY] [--verdicts FILE]
    compare.py simplify PROBE [--program PROGRAM] [--sympy] [--old PROGRAM]
                              [--only CATEGORY] [--verdicts FILE]

PROBE is solve_probe or simplify_probe of this directory, linked with the
library. --old is the interactive program of version 17 or 16, --program that
of this version, --sympy needs SymPy. The relations and expressions are in
relations.txt and expressions.txt. Nothing is taken on trust: every root and
every simplified expression is calculated at random points and compared with
the relation or expression it came from, with the real arithmetic of the
library: odd roots of negative numbers are real, even ones are not numbers.

See TESTING.md at the top of the source tree, and run.sh.
"""

import argparse, collections, math, os, random, re, signal, subprocess, sys, zlib
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))

# ---------------- real arithmetic as the library has it ----------------

class Real(float):
    """A float that is not a number where the library has no real value."""

def _power(a, b):
    a, b = float(a), float(b)
    try:
        if a < 0:
            q = Fraction(b).limit_denominator(60)
            if abs(float(q) - b) < 1e-12 and q.denominator % 2:
                return Real(math.copysign(abs(a) ** b, a if q.numerator % 2 else 1))
            return Real(math.nan)
        return Real(a ** b)
    except (OverflowError, ZeroDivisionError):
        return Real(math.inf)

def _binary(f):
    def g(a, b):
        try:
            return Real(f(float(a), float(b)))
        except ZeroDivisionError:
            return Real(math.nan)
        except OverflowError:
            return Real(math.inf)
    return g

for _name, _f in (('__add__', lambda a, b: a + b), ('__radd__', lambda a, b: b + a),
                  ('__sub__', lambda a, b: a - b), ('__rsub__', lambda a, b: b - a),
                  ('__mul__', lambda a, b: a * b), ('__rmul__', lambda a, b: b * a),
                  ('__truediv__', lambda a, b: a / b), ('__rtruediv__', lambda a, b: b / a)):
    setattr(Real, _name, _binary(_f))
Real.__pow__ = lambda a, b: _power(a, b)
Real.__rpow__ = lambda a, b: _power(b, a)
Real.__neg__ = lambda a: Real(-float(a))
Real.__pos__ = lambda a: a

def _function(g):
    def h(u):
        try:
            return Real(g(float(u)))
        except (ValueError, OverflowError, ZeroDivisionError):
            return Real(math.nan)
    return h

def _lambert(branch):
    def f(x):
        import mpmath
        if x < -1 / math.e or (branch == -1 and x >= 0):
            return math.nan
        return float(mpmath.lambertw(x, branch).real)
    return f

def _digamma(x):
    import mpmath
    return float(mpmath.digamma(x))

FUNCTIONS = {
    'ln': _function(math.log), 'log': _function(math.log), 'exp': _function(math.exp),
    'sin': _function(math.sin), 'cos': _function(math.cos), 'tan': _function(math.tan),
    'asin': _function(math.asin), 'acos': _function(math.acos), 'atan': _function(math.atan),
    'sinh': _function(math.sinh), 'cosh': _function(math.cosh), 'tanh': _function(math.tanh),
    'asinh': _function(math.asinh), 'sqrt': _function(math.sqrt), 'abs': _function(abs),
    'Abs': _function(abs), 'sign': _function(lambda u: (u > 0) - (u < 0)),
    'normcdf': _function(lambda u: 0.5 * math.erfc(-u / math.sqrt(2))),
    'erf': _function(math.erf), 'erfc': _function(math.erfc),
    'lambertw': _function(_lambert(0)), 'lambertwm1': _function(_lambert(-1)),
    'digamma': _function(_digamma),
    'e': Real(math.e), 'E': Real(math.e), 'pi': Real(math.pi), 'Real': Real,
}

def value(text, values):
    """Calculate an expression in the notation of Mathomatic."""
    t = re.sub(r'(?<![\w.])(\d+\.?\d*(?:e[-+]?\d+)?)', r'Real(\1)', text.replace('^', '**'))
    names = dict(FUNCTIONS)
    names.update({k: Real(v) for k, v in values.items()})
    try:
        return float(eval(t, {'__builtins__': {}}, names))
    except Exception:
        return math.nan

def variables(text):
    return sorted(set(re.findall(r'[A-Za-z]\w*', text)) - set(FUNCTIONS))

# ---------------- the systems ----------------

def for_old_program(text):
    """The text for versions without functions: these are written with e^x and roots."""
    out, i = '', 0
    while i < len(text):
        m = re.match(r'(exp|sqrt|sinh|cosh|tanh|abs|ln|sin|cos|tan|asin|acos|atan|asinh|normcdf)\(', text[i:])
        if m and (i == 0 or not (text[i-1].isalnum() or text[i-1] == '_')):
            name = m.group(1)
            j = k = i + len(name) + 1
            depth = 1
            while depth:
                depth += {'(': 1, ')': -1}.get(text[k], 0)
                k += 1
            a = for_old_program(text[j:k-1])
            forms = {'exp': '(e^(%s))', 'sqrt': '((%s)^(1/2))', 'abs': '(((%s)^2)^(1/2))',
                     'sinh': '((e^(%s)-e^(-(%s)))/2)', 'cosh': '((e^(%s)+e^(-(%s)))/2)',
                     'tanh': '((e^(%s)-e^(-(%s)))/(e^(%s)+e^(-(%s))))'}
            if a is None or name not in forms:
                return None             # it has no such function
            out += forms[name] % ((a,) * forms[name].count('%s'))
            i = k
        else:
            out += text[i]
            i += 1
    return out

def program(path, commands, seconds):
    try:
        return subprocess.run([path, '-q', '-c'], input='set no color\nset no display2d\n' + commands + 'quit\n',
                              capture_output=True, text=True, timeout=seconds).stdout
    except subprocess.TimeoutExpired:
        return None

class Timeout(Exception):
    pass

def _alarm(*_):
    raise Timeout

def sympy_names(names):
    import sympy
    loc = {n: sympy.Symbol(n, real=True) for n in names}
    loc.update({'ln': sympy.log, 'e': sympy.E, 'pi': sympy.pi, 'abs': sympy.Abs,
                'normcdf': lambda u: (1 + sympy.erf(u / sympy.sqrt(2))) / 2})
    return loc

# A result of a system for a relation: None if it has none, 'inexpressible' if it cannot even read
# the relation, otherwise a list of roots (text or function, conditional).

def solve_library(probe, relations):
    text = ''.join('%s=%s|%s\n' % (l, r, v) for _, l, r, v in relations)
    out = subprocess.run([probe], input=text, capture_output=True, text=True, timeout=3600).stdout
    results = []
    for block in re.split(r'^(?=\S.*  for \w+:)', out, flags=re.M)[1:]:
        lines = [x.strip() for x in block.split('\n')[1:] if x.strip()]
        if any('no solution' in x or 'not real' in x for x in lines):
            results.append([])
        elif any(x.startswith('status') for x in lines):
            results.append(None)
        else:
            results.append([(x.replace('[conditional]', '').strip(), '[conditional]' in x) for x in lines])
    return results

def solve_old(path, relations):
    results = []
    for _, l, r, v in relations:
        a, b = for_old_program(l), for_old_program(r)
        if a is None or b is None:
            results.append('inexpressible')
            continue
        out = program(path, '%s=%s\nsolve %s\n' % (a, b, v), 20)
        found = re.findall(r'^#\d+: %s = (.*)$' % re.escape(v), out or '', re.M)
        if out and 'no possible values' in out:
            results.append([])
        elif not out or 'Solve successful' not in out or not found:
            results.append(None)
        else:                           # one solution with a variable for each sign
            root = found[-1].strip()
            signs = sorted(set(re.findall(r'\bsign\d*\b', root)))
            roots = []
            for k in range(2 ** len(signs)):
                g = root
                for j, name in enumerate(signs):
                    g = re.sub(r'\b%s\b' % name, '(%d)' % (1 if k >> j & 1 else -1), g)
                roots.append((g, False))
            results.append(roots)
    return results

def solve_sympy(relations):
    import sympy
    results = []
    signal.signal(signal.SIGALRM, _alarm)
    for _, l, r, v in relations:
        names = variables(l + ' ' + r)
        loc = {n: sympy.Symbol(n) for n in names}       # complex, as it solves best
        loc.update({k: f for k, f in sympy_names([]).items()})
        signal.alarm(8)
        try:
            equation = sympy.Eq(sympy.sympify(l.replace('^', '**'), locals=loc),
                                sympy.sympify(r.replace('^', '**'), locals=loc))
            roots = sympy.solve(equation, loc[v])
            roots = [s[loc[v]] if isinstance(s, dict) else s for s in roots]
            if any(s.has(sympy.CRootOf) for s in roots):
                results.append(None)    # no formula
            else:
                others = [n for n in names if n != v]
                results.append([(sympy.lambdify([loc[n] for n in others], s, 'mpmath'), others) for s in roots])
        except Exception:
            results.append(None)
        finally:
            signal.alarm(0)
    return results

# ---------------- checking roots ----------------

def root_values(result, values):
    out = []
    for root, extra in result:
        if callable(root):              # of SymPy, extra is the names of its arguments
            try:
                z = complex(root(*[values[n] for n in extra]))
                if abs(z.imag) <= 1e-9 * (1 + abs(z.real)) and math.isfinite(z.real):
                    out.append((z.real, False))
            except Exception:
                pass
        else:                           # text, extra is true for a conditional root
            x = value(root, values)
            if math.isfinite(x):
                out.append((x, extra))
    return out

def polynomial(left):
    """The coefficients c[i] of the sum of (c)*X^i or (c)*X^(i/n), and n."""
    terms = re.findall(r'\((-?\d+)\)\*X\^(?:\((\d+)/(\d+)\)|(\d+))', left)
    n = max([int(t[2]) for t in terms if t[2]] + [1])
    c = [0] * (1 + max(int(t[1] or t[3]) for t in terms))
    for t in terms:
        c[int(t[1] or t[3])] = int(t[0])
    return c, n

def solve_verdict(relation, result):
    """correct: every root is one, and none is missing; incomplete: one is missing;
    wrong: an unconditional root is none; unsolved."""
    category, l, r, v = relation
    if result is None:
        return 'unsolved'
    if result == 'inexpressible':
        return 'inexpressible'
    rnd = random.Random(zlib.crc32(('%s=%s|%s' % (l, r, v)).encode()))
    false = missing = points = 0
    if category in ('poly', 'roots'):   # numbers as coefficients: the roots are known
        import numpy
        c, n = polynomial(l)
        true = [z.real for z in numpy.roots(c[::-1]) if abs(z.imag) < 1e-7 * max(1, abs(z))]
        wanted = sorted(set(round(t ** n if n > 1 else t, 9) for t in true if n % 2 or n == 1 or t >= -1e-12))
        got = root_values(result, {})
        for x, conditional in got:
            if n % 2 == 0 and x < -1e-12:
                false += 1
                continue
            t = math.copysign(abs(x) ** (1 / n), x) if n > 1 else x
            if abs(sum(k * t ** i for i, k in enumerate(c))) > 1e-7 * sum(abs(k) * abs(t) ** i for i, k in enumerate(c)) \
               and not conditional:
                false += 1
        for w in wanted:
            if not any(abs(w - x) < 2e-3 * max(1, abs(w)) for x, _ in got):
                missing += 1
        points = 1
    else:
        names = variables(l + ' ' + r)
        low, high = (0.5, 2.5) if category == 'typical' else (-2, 2)
        for _ in range(6):
            for _ in range(60):         # a point where the relation is real: the left side from the right one
                values = {n: rnd.uniform(low, high) for n in names if n != l}
                values[l] = value(r, values)
                if math.isfinite(values[l]) and abs(values[l]) <= 1e8:
                    break
            else:
                continue
            points += 1
            x0 = values[v]
            found = False
            for x, conditional in root_values(result, {k: x for k, x in values.items() if k != v}):
                w = dict(values)
                w[v] = x
                if not abs(value(r, w) - value(l, w)) <= 1e-6 * (1 + abs(value(l, w))):
                    false += not conditional
                    continue
                d = (x - x0) / math.pi if category == 'trig' else x - x0     # any period of an angle
                if abs(d - round(d)) < 1e-6 if category == 'trig' else abs(d) <= 1e-6 * max(1, abs(x0)):
                    found = True
            missing += not found
    if points == 0:
        return 'skipped'
    return 'wrong' if false else 'incomplete' if missing else 'correct'

# ---------------- simplifying ----------------

def size(text):
    """The number of operators and function calls, the measure of how simple an expression is."""
    t = text.replace('**', '^').replace(' ', '')
    t = re.sub(r'(\d)e([-+]?\d)', r'\1E\2', t)          # numbers like 1e-05
    t = re.sub(r'\^\(1/2\)', '^h', t).replace('-1*', '-')
    return len(re.findall(r'[-+*/^]', t)) + len(re.findall(r'[A-Za-z]\w*\(', t))

def simplify_library(probe, cases):
    out = subprocess.run([probe], input=''.join(c[1] + '\n' for c in cases), capture_output=True, text=True,
                         timeout=3600).stdout.split('\n')
    return [out[i] if i < len(out) and out[i] else 'ERROR' for i in range(len(cases))]

def simplify_program(path, cases, old):
    results = []
    for _, text, _ in cases:
        if old:
            text = for_old_program(text)
        if text is None:
            results.append('N/A')
            continue
        out = program(path, 'yy=%s\nsimplify\n' % text, 6)
        found = re.findall(r'yy = (.*)', out or '')
        results.append('TIMEOUT' if out is None else found[-1].strip() if len(found) >= 2 else 'ERROR')
    return results

def simplify_sympy(cases):
    import sympy
    results = []
    signal.signal(signal.SIGALRM, _alarm)
    for _, text, _ in cases:
        signal.alarm(10)
        try:
            e = sympy.simplify(sympy.sympify(text.replace('^', '**'), locals=sympy_names('XAB')))
            results.append(re.sub(r'\bE\b', 'e', str(e)).replace('**', '^'))
        except Timeout:
            results.append('TIMEOUT')
        except Exception:
            results.append('ERROR')
        finally:
            signal.alarm(0)
    return results

def simplify_verdict(case, result):
    """reached: equal to the expression and at most one operator longer than its simple form;
    longer: equal; wrong: not equal; or what went wrong."""
    _, text, target = case
    if result in ('TIMEOUT', 'ERROR', 'N/A'):
        return result.lower()
    rnd = random.Random(zlib.crc32(text.encode()))
    points = 0
    for _ in range(40):
        values = {k: rnd.uniform(.3, 3) for k in 'XAB'}
        a = value(text, values)
        if not math.isfinite(a) or abs(a) > 1e9:
            continue
        if not abs(a - value(result, values)) <= 1e-6 * (1 + abs(a)):
            return 'wrong'
        points += 1
        if points >= 6:
            break
    return 'reached' if size(result) <= size(target) + 1 else 'longer'

# ---------------- the tables ----------------

def read(name, only):
    cases = []
    for line in open(os.path.join(HERE, name)):
        if line.strip() and not line.startswith('#'):
            parts = line.rstrip('\n').split('|')
            if only is None or parts[0] == only:
                cases.append(parts)
    return cases

def table(cases, systems, good):
    categories = list(dict.fromkeys(c[0] for c in cases))
    print('%-9s %4s  %s' % ('', '', '  '.join('%-22s' % name for name, _ in systems)))
    for category in categories + ['all']:
        rows = [i for i, c in enumerate(cases) if category in (c[0], 'all')]
        cells = []
        for _, verdicts in systems:
            count = collections.Counter(verdicts[i] for i in rows)
            others = ', '.join('%d %s' % (n, k) for k, n in sorted(count.items()) if k != good)
            cells.append('%-22s' % ('%3d%s' % (count[good], ' (' + others + ')' if others else ''))[:22])
        print('%-9s %4d  %s' % (category, len(rows), '  '.join(cells)))

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('what', choices=['solve', 'simplify'])
    p.add_argument('probe')
    p.add_argument('--program')
    p.add_argument('--old')
    p.add_argument('--sympy', action='store_true')
    p.add_argument('--only')
    p.add_argument('--verdicts')
    a = p.parse_args()
    systems = []
    if a.what == 'solve':
        cases = []
        for category, relation, variable in read('relations.txt', a.only):
            left, right = relation.split('=', 1)
            cases.append((category, left, right, variable))
        results = [('library', solve_library(a.probe, cases))]
        if a.old:
            results.append(('old program', solve_old(a.old, cases)))
        if a.sympy:
            results.append(('SymPy', solve_sympy(cases)))
        systems = [(name, [solve_verdict(c, r) for c, r in zip(cases, rs)]) for name, rs in results]
        print('Solved: all roots right and none missing. In parentheses what else there was.')
        table(cases, systems, 'correct')
        lines = ['%s|%s=%s|%s' % c for c in cases]
    else:
        cases = read('expressions.txt', a.only)
        results = [('library', simplify_library(a.probe, cases))]
        if a.program:
            results.append(('program', simplify_program(a.program, cases, False)))
        if a.old:
            results.append(('old program', simplify_program(a.old, cases, True)))
        if a.sympy:
            results.append(('SymPy', simplify_sympy(cases)))
        systems = [(name, [simplify_verdict(c, r) for c, r in zip(cases, rs)]) for name, rs in results]
        print('Simplified: equal to the expression, and at most one operator longer than its simple form.')
        table(cases, systems, 'reached')
        lines = ['%s|%s' % (c[0], c[1]) for c in cases]
    if a.verdicts:
        with open(a.verdicts, 'w') as f:
            f.write('# ' + ' '.join(name.replace(' ', '-') for name, _ in systems) + '\n')
            for i, line in enumerate(lines):
                f.write('%s\t%s\n' % (' '.join(v[i] for _, v in systems), line))

if __name__ == '__main__':
    main()
