#pragma once
// Console module — placeholder until M5. Interface stub so the build graph is complete.
namespace console {
class Console
{
public:
    void prepare(double sampleRate) { sampleRate_ = sampleRate; }
    double sampleRate() const { return sampleRate_; }
private:
    double sampleRate_ = 48000.0;
};
}
