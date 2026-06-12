#pragma once

#include <chrono>

#include "PiSubmarine/Control/Api/Input/ISink.h"
#include "PiSubmarine/Control/IDeserializer.h"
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
            ::PiSubmarine::Udp::Api::IReceiver& receiver);

        void Tick(const std::chrono::nanoseconds& uptime, const std::chrono::nanoseconds& deltaTime) override;

    private:
        Api::Input::ISink& m_Sink;
        const ::PiSubmarine::Control::IDeserializer& m_Deserializer;
        ::PiSubmarine::Udp::Api::IReceiver& m_Receiver;
    };
}
