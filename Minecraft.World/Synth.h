#pragma once
class Synth
{
public:
#ifdef XSDK_PORT
    virtual ~Synth() {}
#endif
    virtual double getValue(double x, double y) = 0;

    doubleArray create(int width, int height);
};

