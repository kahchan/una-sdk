#ifndef SERVICE_HPP
#define SERVICE_HPP

#include "SDK/Kernel/Kernel.hpp"

// The app format needs a service; this one waits to be stopped.
class Service
{
public:
    explicit Service(SDK::Kernel &kernel) : mKernel(kernel) {}

    void run();

private:
    SDK::Kernel &mKernel;
};

#endif // SERVICE_HPP
