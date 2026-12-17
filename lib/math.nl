export const float PI = 3.141592653589793;
export const float E = 2.718281828459045;

export extern func sqrt(float x) -> float;
export extern func pow(float base, float exponent) -> float;
export extern func sin(float x) -> float;
export extern func cos(float x) -> float;
export extern func tan(float x) -> float;
export extern func exp(float x) -> float;
export extern func log(float x) -> float;
export extern func floor(float x) -> float;
export extern func ceil(float x) -> float;
export extern func round(float x) -> float;

export func abs(float x) -> float
{
    if (x < 0) { return -x; }
    return x;
}

export func min(float a, float b) -> float
{
    if (a < b) { return a; }
    return b;
}

export func max(float a, float b) -> float
{
    if (a > b) { return a; }
    return b;
}

export func absInt(int x) -> int
{
    if (x < 0) { return -x; }
    return x;
}

export func minInt(int a, int b) -> int
{
    if (a < b) { return a; }
    return b;
}

export func maxInt(int a, int b) -> int
{
    if (a > b) { return a; }
    return b;
}

export func sign(int x) -> int
{
    if (x < 0) { return -1; }
    if (x > 0) { return 1; }
    return 0;
}

export func powInt(int base, int exponent) -> int
{
    if (exponent < 0) { throw "powInt needs a non-negative exponent"; }
    int result = 1;
    for (int i = 0; i < exponent; i++) { result *= base; }
    return result;
}
