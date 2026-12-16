int a = 10;
int b = 5;
int c = toInt(input());
int res = (a + b) * c;
print(res);

func MakeNegative(int value) -> int
{
    return value * -1;
}

int resNegative = MakeNegative(res);
print(resNegative);