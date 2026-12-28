# SMT-LIB 2.7 operator coverage
# Working boundary
Inference consumes independently recorded concrete binary execution structures, operands, results, dependencies and effects. Trusted primitive interpretations give those structures their semantics. Candidates are symbolic transition systems. Canonical TinyMemory semantics are used for subsequent verification.
This tracker records the standalone project. Every status starts pending. Completion requires evidence for the full stated rank/index family; restricted support must state its restriction. Representation, recovery proof and binary frontend evidence are separate columns.
## Sequence
0. Many-sorted concrete trace representation and shared dependencies; trace-input inference; primitive grounding and observed-trace reconstruction.
1. Core Bool/equality/ite; BV literals/arithmetic/bitwise operations; concat/extract/extensions/bvcomp.
2. Comparisons, shifts, repeat and rotations; branch-decision computations.
3. Array select/store; ordered memory effects, address dependencies and guarded transitions.
4. BV multiplication, division/remainders, overflow and Int conversions.
5. Int, Real and mixed arithmetic.
6. FloatingPoint and rounding.
7. UnicodeStrings and regular languages.
8. Open-ended function/datatype schemas and binding constructs; agree their execution-evidence boundary before implementation.
9. Full rank/index audit and mixed-operator checks.
Sequencing is a work order, not additional proof assumptions. Ask before substantive changes.
## Status rules
pending: no accepted evidence linked. partial: evidence with an explicit restricted rank or scope. checked: linked evidence establishes the entire row obligation.
Recovery proof claims must state the concrete evidence hypotheses and the validity domain separately. A canonical comparison is verification evidence, not an inference input.
BV operator denominator: 46 families; literal schemas are listed separately. No operator family is currently marked complete.
Ranks: BV(m) has m>0; FP(eb,sb) has eb,sb>1; A,B are sort parameters. N-ary behavior follows the listed declaration attributes.
## Operator catalog
Catalog data: [SMT-LIB inventory](standards/smtlib-2.7/inventory.json).
### Core
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `true` | Bool constant | pending | pending | pending |
| `false` | Bool constant | pending | pending | pending |
| `not` | Bool → Bool | pending | pending | pending |
| `=>` | Bool × Bool → Bool; right-assoc | pending | pending | pending |
| `and` | Bool × Bool → Bool; left-assoc | pending | pending | pending |
| `or` | Bool × Bool → Bool; left-assoc | pending | pending | pending |
| `xor` | Bool × Bool → Bool; left-assoc | pending | pending | pending |
| `=` | A × A → Bool; chainable | pending | pending | pending |
| `distinct` | A × A → Bool; pairwise | pending | pending | pending |
| `ite` | Bool × A × A → A | pending | pending | pending |
### FixedSizeBitVectors
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `concat` | BV(i) × BV(j) → BV(i+j) | pending | pending | pending |
| `extract` | indexed i,j; BV(m) → BV(i−j+1) | pending | pending | pending |
| `bvnot` | BV(m) → BV(m) | pending | pending | pending |
| `bvneg` | BV(m) → BV(m) | pending | pending | pending |
| `bvand` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvor` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvadd` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvmul` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvudiv` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvurem` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvshl` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvlshr` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvult` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvnego` | BV(m) → Bool | pending | pending | pending |
| `bvuaddo` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvsaddo` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvumulo` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvsmulo` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `ubv_to_int` | BV(m) → Int | pending | pending | pending |
| `sbv_to_int` | BV(m) → Int | pending | pending | pending |
| `int_to_bv` | indexed m; Int → BV(m) | pending | pending | pending |
| `bvnand` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvnor` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvxor` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvxnor` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvsub` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvcomp` | BV(m) × BV(m) → BV(1) | pending | pending | pending |
| `bvsdiv` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvsrem` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvsmod` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvashr` | BV(m) × BV(m) → BV(m) | pending | pending | pending |
| `bvusubo` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvssubo` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvsdivo` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `repeat` | indexed n≥1; BV(m) → BV(n*m) | pending | pending | pending |
| `zero_extend` | indexed n≥0; BV(m) → BV(m+n) | pending | pending | pending |
| `sign_extend` | indexed n≥0; BV(m) → BV(m+n) | pending | pending | pending |
| `rotate_left` | indexed n≥0; BV(m) → BV(m) | pending | pending | pending |
| `rotate_right` | indexed n≥0; BV(m) → BV(m) | pending | pending | pending |
| `bvule` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvugt` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvuge` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvslt` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvsle` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvsgt` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `bvsge` | BV(m) × BV(m) → Bool | pending | pending | pending |
| `#bX` | binary literal; width from digits | pending | pending | pending |
| `#xX` | hexadecimal literal; width 4*digits | pending | pending | pending |
| `(_ bvX n)` | indexed decimal literal; n>0, 0≤X<2^n | pending | pending | pending |
### ArraysEx
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `select` | Array(A,B) × A → B | pending | pending | pending |
| `store` | Array(A,B) × A × B → Array(A,B) | pending | pending | pending |
### Ints
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `NUMERAL` | Int literal | pending | pending | pending |
| `unary -` | Int → Int | pending | pending | pending |
| `binary -` | Int × Int → Int; left-assoc | pending | pending | pending |
| `+` | Int × Int → Int; left-assoc | pending | pending | pending |
| `*` | Int × Int → Int; left-assoc | pending | pending | pending |
| `**` | Int × Int → Int | pending | pending | pending |
| `div` | Int × Int → Int | pending | pending | pending |
| `mod` | Int × Int → Int | pending | pending | pending |
| `abs` | Int → Int | pending | pending | pending |
| `<=` | Int × Int → Bool; chainable | pending | pending | pending |
| `<` | Int × Int → Bool; chainable | pending | pending | pending |
| `>=` | Int × Int → Bool; chainable | pending | pending | pending |
| `>` | Int × Int → Bool; chainable | pending | pending | pending |
| `divisible` | indexed n>0; Int → Bool | pending | pending | pending |
### Reals
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `NUMERAL` | Real literal | pending | pending | pending |
| `DECIMAL` | Real literal | pending | pending | pending |
| `unary -` | Real → Real | pending | pending | pending |
| `binary -` | Real × Real → Real; left-assoc | pending | pending | pending |
| `+` | Real × Real → Real; left-assoc | pending | pending | pending |
| `*` | Real × Real → Real; left-assoc | pending | pending | pending |
| `/` | Real × Real → Real; left-assoc | pending | pending | pending |
| `<=` | Real × Real → Bool; chainable | pending | pending | pending |
| `<` | Real × Real → Bool; chainable | pending | pending | pending |
| `>=` | Real × Real → Bool; chainable | pending | pending | pending |
| `>` | Real × Real → Bool; chainable | pending | pending | pending |
### Reals_Ints
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `to_real` | Int → Real | pending | pending | pending |
| `to_int` | Real → Int; floor | pending | pending | pending |
| `is_int` | Real → Bool | pending | pending | pending |
### FloatingPoint
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `roundNearestTiesToEven` | RoundingMode constant | pending | pending | pending |
| `RNE` | alias of roundNearestTiesToEven | pending | pending | pending |
| `roundNearestTiesToAway` | RoundingMode constant | pending | pending | pending |
| `RNA` | alias of roundNearestTiesToAway | pending | pending | pending |
| `roundTowardPositive` | RoundingMode constant | pending | pending | pending |
| `RTP` | alias of roundTowardPositive | pending | pending | pending |
| `roundTowardNegative` | RoundingMode constant | pending | pending | pending |
| `RTN` | alias of roundTowardNegative | pending | pending | pending |
| `roundTowardZero` | RoundingMode constant | pending | pending | pending |
| `RTZ` | alias of roundTowardZero | pending | pending | pending |
| `fp` | BV(1) × BV(eb) × BV(sb−1) → FP(eb,sb) | pending | pending | pending |
| `+oo` | indexed eb,sb; FP(eb,sb) constant | pending | pending | pending |
| `-oo` | indexed eb,sb; FP(eb,sb) constant | pending | pending | pending |
| `+zero` | indexed eb,sb; FP(eb,sb) constant | pending | pending | pending |
| `-zero` | indexed eb,sb; FP(eb,sb) constant | pending | pending | pending |
| `NaN` | indexed eb,sb; FP(eb,sb) constant | pending | pending | pending |
| `fp.abs` | FP → FP | pending | pending | pending |
| `fp.neg` | FP → FP | pending | pending | pending |
| `fp.add` | RM × FP × FP → FP | pending | pending | pending |
| `fp.sub` | RM × FP × FP → FP | pending | pending | pending |
| `fp.mul` | RM × FP × FP → FP | pending | pending | pending |
| `fp.div` | RM × FP × FP → FP | pending | pending | pending |
| `fp.fma` | RM × FP × FP × FP → FP | pending | pending | pending |
| `fp.sqrt` | RM × FP → FP | pending | pending | pending |
| `fp.roundToIntegral` | RM × FP → FP | pending | pending | pending |
| `fp.rem` | FP × FP → FP | pending | pending | pending |
| `fp.min` | FP × FP → FP | pending | pending | pending |
| `fp.max` | FP × FP → FP | pending | pending | pending |
| `fp.leq` | FP × FP → Bool; chainable | pending | pending | pending |
| `fp.lt` | FP × FP → Bool; chainable | pending | pending | pending |
| `fp.geq` | FP × FP → Bool; chainable | pending | pending | pending |
| `fp.gt` | FP × FP → Bool; chainable | pending | pending | pending |
| `fp.eq` | FP × FP → Bool; chainable | pending | pending | pending |
| `fp.isNormal` | FP → Bool | pending | pending | pending |
| `fp.isSubnormal` | FP → Bool | pending | pending | pending |
| `fp.isZero` | FP → Bool | pending | pending | pending |
| `fp.isInfinite` | FP → Bool | pending | pending | pending |
| `fp.isNaN` | FP → Bool | pending | pending | pending |
| `fp.isNegative` | FP → Bool | pending | pending | pending |
| `fp.isPositive` | FP → Bool | pending | pending | pending |
| `to_fp [reinterpret BV]` | indexed eb,sb; BV(eb+sb) → FP(eb,sb) | pending | pending | pending |
| `to_fp [FP conversion]` | indexed eb,sb; RM × FP(mb,nb) → FP(eb,sb) | pending | pending | pending |
| `to_fp [Real conversion]` | indexed eb,sb; RM × Real → FP(eb,sb) | pending | pending | pending |
| `to_fp [signed BV]` | indexed eb,sb; RM × BV(m) → FP(eb,sb) | pending | pending | pending |
| `to_fp_unsigned` | indexed eb,sb; RM × BV(m) → FP(eb,sb) | pending | pending | pending |
| `fp.to_ubv` | indexed m; RM × FP → BV(m) | pending | pending | pending |
| `fp.to_sbv` | indexed m; RM × FP → BV(m) | pending | pending | pending |
| `fp.to_real` | FP → Real | pending | pending | pending |
### UnicodeStrings
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `_ char H` | indexed code point; String constant | pending | pending | pending |
| `STRING` | String literal | pending | pending | pending |
| `str.++` | String × String → String; left-assoc | pending | pending | pending |
| `str.len` | String → Int | pending | pending | pending |
| `str.<` | String × String → Bool; chainable | pending | pending | pending |
| `str.<=` | String × String → Bool; chainable | pending | pending | pending |
| `str.to_re` | String → RegLan | pending | pending | pending |
| `str.in_re` | String × RegLan → Bool | pending | pending | pending |
| `re.none` | RegLan constant | pending | pending | pending |
| `re.all` | RegLan constant | pending | pending | pending |
| `re.allchar` | RegLan constant | pending | pending | pending |
| `re.++` | RegLan × RegLan → RegLan; left-assoc | pending | pending | pending |
| `re.union` | RegLan × RegLan → RegLan; left-assoc | pending | pending | pending |
| `re.inter` | RegLan × RegLan → RegLan; left-assoc | pending | pending | pending |
| `re.diff` | RegLan × RegLan → RegLan; left-assoc | pending | pending | pending |
| `re.*` | RegLan → RegLan | pending | pending | pending |
| `re.comp` | RegLan → RegLan | pending | pending | pending |
| `re.+` | RegLan → RegLan | pending | pending | pending |
| `re.opt` | RegLan → RegLan | pending | pending | pending |
| `str.at` | String × Int → String | pending | pending | pending |
| `str.substr` | String × Int × Int → String | pending | pending | pending |
| `str.prefixof` | String × String → Bool | pending | pending | pending |
| `str.suffixof` | String × String → Bool | pending | pending | pending |
| `str.contains` | String × String → Bool | pending | pending | pending |
| `str.indexof` | String × String × Int → Int | pending | pending | pending |
| `str.replace` | String × String × String → String | pending | pending | pending |
| `str.replace_all` | String × String × String → String | pending | pending | pending |
| `str.replace_re` | String × RegLan × String → String | pending | pending | pending |
| `str.replace_re_all` | String × RegLan × String → String | pending | pending | pending |
| `re.range` | String × String → RegLan | pending | pending | pending |
| `re.^` | indexed n≥0; RegLan → RegLan | pending | pending | pending |
| `re.loop` | indexed n1,n2≥0; RegLan → RegLan | pending | pending | pending |
| `str.is_digit` | String → Bool | pending | pending | pending |
| `str.to_code` | String → Int | pending | pending | pending |
| `str.to_int` | String → Int | pending | pending | pending |
| `str.from_code` | Int → String | pending | pending | pending |
| `str.from_int` | Int → String | pending | pending | pending |
### HO-Core
| Operator | Rank/index | Term/evaluation | Recovery proof | Binary trace evidence |
|---|---|---|---|---|
| `@` | (-> A B) × A → B; left-assoc | pending | pending | pending |
## Standard schemas and term forms
| Form | Status |
|---|---|
| Free variables and declared constants | pending |
| Declared ranked functions and generic application | pending |
| Indexed identifiers and legal index validation | pending |
| Sort-qualified identifiers | pending |
| Associative, chainable, pairwise and right-associative applications | pending |
| Parallel let bindings and shared-node evaluation | pending |
| Annotations | pending |
| Permitted Int-to-Real coercion | pending |
| Datatype constructors | pending |
| Datatype selectors | pending |
| Datatype testers | pending |
| Match and pattern-bound variables | pending |
| Universal quantification | pending |
| Existential quantification | pending |
| Lambda/map values and application | pending |
| Defined functions and constants | pending |
| Recursive and mutually recursive definitions | pending |
| User-declared sorts and sort parameters | pending |
## Cross-operator obligations
| Obligation | Status |
|---|---|
| Faithful binary-event decoding and primitive grounding | pending |
| Shared dependency identities across all outputs/effects | pending |
| Concrete input provenance and parameter correspondence | pending |
| Observed-trace reconstruction | pending |
| Candidate validity-domain hypotheses | pending |
| Branch computations and guarded paths | pending |
| Memory ordering and alias dependencies | pending |
| Admissible interpretations of unspecified standard results | pending |
| Binder scope and capture avoidance | pending |
Solver session commands are outside the term/operator catalog. Extensions receive explicitly labeled separate rows.
