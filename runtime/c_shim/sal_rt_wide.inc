// Little-endian base-ten digits. Scale alignment needs at most 62 digits,
// and the full product of two coefficients fits in 68.
enum { PRECISION = 34, PLACES = 2 * PRECISION };

static int unpack(Wide value, uint8_t *digits) {
    Wide magnitude = value < 0 ? -value : value;
    int length = 0;
    while (magnitude) {
        digits[length++] = (uint8_t)(magnitude % 10);
        magnitude /= 10;
    }
    return length;
}

static int64_t finish(const uint8_t *digits, int scale, bool negative) {
    int upper = PLACES;
    while (upper && !digits[upper - 1]) --upper;
    if (!upper) return make_decimal(0, 0);
    int lower = 0;
    while (lower < scale && !digits[lower]) ++lower;
    if (upper - lower > PRECISION || scale - lower > 28) return sal_rt_set_trap(1);
    Wide magnitude = 0;
    while (upper > lower) magnitude = magnitude * 10 + digits[--upper];
    return make_decimal(negative ? -magnitude : magnitude, scale - lower);
}

static int64_t combine(int64_t left, int64_t right, bool subtract) {
    Decimal *first = decimal(left), *second = decimal(right);
    if (!first || !second) return 0;
    int scale = first->scale > second->scale ? first->scale : second->scale;
    uint8_t lhs[PLACES] = {0}, rhs[PLACES] = {0};
    unpack(first->mantissa, lhs + (scale - first->scale));
    unpack(second->mantissa, rhs + (scale - second->scale));
    bool negative = first->mantissa < 0;
    bool difference = negative != ((second->mantissa < 0) != subtract);
    bool reverse = false;
    if (difference) {
        for (int index = PLACES - 1; index >= 0; --index) {
            if (lhs[index] == rhs[index]) continue;
            reverse = lhs[index] < rhs[index];
            break;
        }
    }
    int carry = 0;
    for (int index = 0; index < PLACES; ++index) {
        int total = difference ? lhs[index] - rhs[index] : lhs[index] + rhs[index];
        total = (reverse ? -total : total) + carry;
        carry = (total >= 10) - (total < 0);
        lhs[index] = (uint8_t)(total - 10 * carry);
    }
    return finish(lhs, scale, negative != reverse);
}

int64_t sal_rt_dec_add(int64_t left, int64_t right) { return combine(left, right, false); }
int64_t sal_rt_dec_sub(int64_t left, int64_t right) { return combine(left, right, true); }

int64_t sal_rt_dec_mul(int64_t left, int64_t right) {
    Decimal *first = decimal(left), *second = decimal(right);
    if (!first || !second) return 0;
    uint8_t lhs[PRECISION], rhs[PRECISION], digits[PLACES] = {0};
    int rows = unpack(first->mantissa, lhs);
    int columns = unpack(second->mantissa, rhs);
    for (int row = 0; row < rows; ++row) {
        int carry = 0;
        for (int column = 0; column < columns; ++column) {
            int total = digits[row + column] + lhs[row] * rhs[column] + carry;
            digits[row + column] = (uint8_t)(total % 10);
            carry = total / 10;
        }
        digits[row + columns] = (uint8_t)carry;
    }
    return finish(digits, first->scale + second->scale,
                  (first->mantissa < 0) != (second->mantissa < 0));
}
