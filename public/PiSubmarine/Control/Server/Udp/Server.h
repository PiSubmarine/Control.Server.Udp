#pragma once

#include <chrono>

#include "PiSubmarine/Control/Api/Input/ISink.h"
#include "PiSubmarine/Control/IDeserializer.h"
#include "PiSubmarine/Lease/Api/ILeaseSecretProvider.h"
#include "PiSubmarine/Security/Aead/Api/IProvider.h"
#include "PiSubmarine/Time/ITickable.h"
#include "PiSubmarine/Udp/Api/IReceiver.h"

namespace PiSubmarine::Control::Server::Udp
{
    class Server final : public Time::ITickable
    {
    public:
        Server(
            Api::Input::ISink& sink,
            const ::PiSubmarine::Control::IDeserializer& deserializer,
            const Lease::Api::ILeaseSecretProvider& leaseSecretProvider,
            const ::PiSubmarine::Security::Aead::Api::IProvider& aeadProvider,
            ::PiSubmarine::Udp::Api::IReceiver& receiver);

        void Tick(const std::chrono::nanoseconds& uptime, const std::chrono::nanoseconds& deltaTime) override;

    private:
        Api::Input::ISink& m_Sink;
        const ::PiSubmarine::Control::IDeserializer& m_Deserializer;
        const Lease::Api::ILeaseSecretProvider& m_LeaseSecretProvider;
        const ::PiSubmarine::Security::Aead::Api::IProvider& m_AeadProvider;
        ::PiSubmarine::Udp::Api::IReceiver& m_Receiver;
    };
}
