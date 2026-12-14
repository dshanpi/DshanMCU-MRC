#include <cstdint>
#include <modules/sensors/Integrator.hpp>

extern "C" bool px4_delta(const int32_t a[3],const int32_t g[3],uint32_t us,float result[6])
{
    static sensors::Integrator accel;
    static sensors::IntegratorConing gyro;
    constexpr float kA=0.00980665f, kG=0.00001745329252f;
    const float dt=(us>=1000 && us<=50000)?us*1e-6f:0.0f;
    accel.put(matrix::Vector3f(a[0]*kA,-a[1]*kA,-a[2]*kA),dt);
    gyro.put(matrix::Vector3f(g[0]*kG,-g[1]*kG,-g[2]*kG),dt);
    matrix::Vector3f dv,da;
    uint32_t tv=0,ta=0;
    if (!accel.reset(dv,tv) || !gyro.reset(da,ta) || tv!=us || ta!=us) return false;
    for (unsigned i=0;i<3;++i) {
        result[i]=da(i);
        result[3+i]=dv(i);
    }
    return true;
}
