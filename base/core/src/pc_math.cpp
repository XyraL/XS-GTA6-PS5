#include "core/pc_mods.hpp"

/* The mathematics of the C library, for mods. */

namespace ol::pc {

namespace {

/* The functions below need the processor's long numbers with all of their digits. */
class AllDigits {
  public:
    AllDigits() : before_(libc::setNumberMode(libc::wideNumbers)) {}
    ~AllDigits() { libc::setNumberMode(before_); }
    AllDigits(const AllDigits &) = delete;
    AllDigits &operator=(const AllDigits &) = delete;

  private:
    uint16_t before_;
};

using One = double(double);
using Two = double(double, double);

template <One *work> double OL_PC one(double x) {
    const AllDigits mode;
    return work(x);
}

template <One *work> float OL_PC oneShort(float x) {
    const AllDigits mode;
    return static_cast<float>(work(static_cast<double>(x)));
}

template <Two *work> double OL_PC two(double x, double y) {
    const AllDigits mode;
    return work(x, y);
}

template <Two *work> float OL_PC twoShort(float x, float y) {
    const AllDigits mode;
    return static_cast<float>(work(static_cast<double>(x), static_cast<double>(y)));
}

double root(double x) {
    return __builtin_sqrt(x);
}

double size(double x) {
    return __builtin_fabs(x);
}

double smaller(double x, double y) {
    return y != y || x < y ? x : y;
}

double larger(double x, double y) {
    return y != y || x > y ? x : y;
}

double withSign(double x, double y) {
    return __builtin_copysign(x, y);
}

double withoutRest(double x) {
    return x < 0 ? libc::ceil(x) : libc::floor(x);
}

/* A half goes away from zero. */
double rounded(double x) {
    constexpr double half = 0.5;
    const double whole = withoutRest(x);
    return size(x - whole) >= half ? whole + withSign(1, x) : whole;
}

/* A half goes to the even one. */
double nearest(double x) {
    constexpr double half = 0.5;
    const double down = libc::floor(x);
    const double rest = x - down;
    const bool goesUp = rest > half || (rest == half && libc::remainder(down, 2) != 0);
    return withSign(goesUp ? down + 1 : down, x);
}

double arcTangent(double x) {
    return libc::atan2(x, 1);
}

double exp2(double x) {
    return libc::power(2, x);
}

double lessOne(double x) {
    return libc::exp(x) - 1;
}

double logOfMore(double x) {
    return libc::log(1 + x);
}

double sineOfArea(double x) {
    return (libc::exp(x) - libc::exp(-x)) / 2;
}

double cosineOfArea(double x) {
    return (libc::exp(x) + libc::exp(-x)) / 2;
}

double tangentOfArea(double x) {
    constexpr double large = 20;
    return size(x) > large ? withSign(1, x) : sineOfArea(x) / cosineOfArea(x);
}

double thirdRoot(double x) {
    constexpr double third = 1.0 / 3.0;
    return x == 0 ? x : withSign(libc::power(size(x), third), x);
}

double diagonal(double x, double y) {
    return root((x * x) + (y * y));
}

/* --- Those with other kinds of values ----------------------------------------------------------------- */

double OL_PC split(double x, double *whole) {
    const AllDigits mode;
    *whole = withoutRest(x);
    return withSign(x - *whole, x);
}

float OL_PC splitShort(float x, float *whole) {
    const AllDigits mode;
    *whole = static_cast<float>(withoutRest(static_cast<double>(x)));
    return x - *whole;
}

double OL_PC scale(double x, int32_t exponent) {
    const AllDigits mode;
    return libc::scale(x, exponent);
}

float OL_PC scaleShort(float x, int32_t exponent) {
    return static_cast<float>(scale(static_cast<double>(x), exponent));
}

double OL_PC splitExponent(double x, int32_t *exponent) {
    const AllDigits mode;
    return libc::splitExponent(x, exponent);
}

int32_t OL_PC roundToInt(double x) {
    const AllDigits mode;
    return static_cast<int32_t>(rounded(x));
}

int32_t OL_PC roundShortToInt(float x) {
    return roundToInt(static_cast<double>(x));
}

int64_t OL_PC roundToLong(double x) {
    const AllDigits mode;
    return static_cast<int64_t>(rounded(x));
}

int32_t OL_PC nearestToInt(double x) {
    const AllDigits mode;
    return static_cast<int32_t>(nearest(x));
}

int32_t OL_PC nearestShortToInt(float x) {
    return nearestToInt(static_cast<double>(x));
}

/* As the C library of Windows counts them. */
int16_t OL_PC kindOf(double x) {
    constexpr int16_t infinite = 1;
    constexpr int16_t noNumber = 2;
    constexpr int16_t normal = -1;
    if (x != x) {
        return noNumber;
    }
    return static_cast<int16_t>(x == 0 ? 0 : (__builtin_isinf(x) ? infinite : normal));
}

int16_t OL_PC kindOfShort(float x) {
    return kindOf(static_cast<double>(x));
}

int32_t OL_PC isFinite(double x) {
    return kindOf(x) <= 0 ? 1 : 0;
}

int32_t OL_PC isNoNumber(double x) {
    return x != x ? 1 : 0;
}

int32_t OL_PC hasSign(double x) {
    return __builtin_signbit(x) != 0 ? 1 : 0;
}

int32_t OL_PC hasSignShort(float x) {
    return __builtin_signbit(x) != 0 ? 1 : 0;
}

} // namespace

/* Each is there for long and short numbers. */
#define OL_PC_ONE(name, work) OL_PC_ENTRY(name, one<work>), OL_PC_ENTRY(name "f", oneShort<work>)
#define OL_PC_TWO(name, work) OL_PC_ENTRY(name, two<work>), OL_PC_ENTRY(name "f", twoShort<work>)

List<const PcFunction> mathFunctions() {
    static const PcFunction all[] = {
        OL_PC_ONE("sin", libc::sin),
        OL_PC_ONE("cos", libc::cos),
        OL_PC_ONE("tan", libc::tan),
        OL_PC_ONE("asin", libc::asin),
        OL_PC_ONE("acos", libc::acos),
        OL_PC_ONE("atan", arcTangent),
        OL_PC_TWO("atan2", libc::atan2),
        OL_PC_ONE("sinh", sineOfArea),
        OL_PC_ONE("cosh", cosineOfArea),
        OL_PC_ONE("tanh", tangentOfArea),
        OL_PC_ONE("exp", libc::exp),
        OL_PC_ONE("exp2", exp2),
        OL_PC_ONE("expm1", lessOne),
        OL_PC_ONE("log", libc::log),
        OL_PC_ONE("log2", libc::log2),
        OL_PC_ONE("log10", libc::log10),
        OL_PC_ONE("log1p", logOfMore),
        OL_PC_TWO("pow", libc::power),
        OL_PC_ONE("sqrt", root),
        OL_PC_ONE("cbrt", thirdRoot),
        OL_PC_TWO("hypot", diagonal),
        OL_PC_TWO("_hypot", diagonal),
        OL_PC_ONE("fabs", size),
        OL_PC_ONE("floor", libc::floor),
        OL_PC_ONE("ceil", libc::ceil),
        OL_PC_ONE("trunc", withoutRest),
        OL_PC_ONE("round", rounded),
        OL_PC_ONE("nearbyint", nearest),
        OL_PC_ONE("rint", nearest),
        OL_PC_TWO("fmod", libc::remainder),
        OL_PC_TWO("fmin", smaller),
        OL_PC_TWO("fmax", larger),
        OL_PC_TWO("copysign", withSign),
        OL_PC_TWO("_copysign", withSign),
        OL_PC_ENTRY("modf", split),
        OL_PC_ENTRY("modff", splitShort),
        OL_PC_ENTRY("ldexp", scale),
        OL_PC_ENTRY("scalbn", scale),
        OL_PC_ENTRY("scalbnf", scaleShort),
        OL_PC_ENTRY("frexp", splitExponent),
        OL_PC_ENTRY("lround", roundToInt),
        OL_PC_ENTRY("lroundf", roundShortToInt),
        OL_PC_ENTRY("llround", roundToLong),
        OL_PC_ENTRY("lrint", nearestToInt),
        OL_PC_ENTRY("lrintf", nearestShortToInt),
        OL_PC_ENTRY("_dclass", kindOf),
        OL_PC_ENTRY("_fdclass", kindOfShort),
        OL_PC_ENTRY("_finite", isFinite),
        OL_PC_ENTRY("_isnan", isNoNumber),
        OL_PC_ENTRY("_dsign", hasSign),
        OL_PC_ENTRY("_fdsign", hasSignShort),
    };
    return all;
}

} // namespace ol::pc
