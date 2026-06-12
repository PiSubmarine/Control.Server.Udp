#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "PiSubmarine/Control/Api/Input/ISinkMock.h"
#include "PiSubmarine/Control/IDeserializerMock.h"
#include "PiSubmarine/Control/Server/Udp/Server.h"
#include "PiSubmarine/Error/Api/MakeError.h"
#include "PiSubmarine/Udp/Api/IReceiverMock.h"

namespace PiSubmarine::Control::Server::Udp
{
    namespace
    {
        using ::testing::_;
        using ::testing::Return;
        using ::testing::StrictMock;
    }

    TEST(ServerTest, TickSubmitsDeserializedCommands)
    {
        StrictMock<Api::Input::ISinkMock> sink;
        StrictMock<::PiSubmarine::Control::IDeserializerMock> deserializer;
        StrictMock<::PiSubmarine::Udp::Api::IReceiverMock> receiver;

        Server server(sink, deserializer, receiver);

        const ::PiSubmarine::Udp::Api::Datagram datagram{
            .Peer = ::PiSubmarine::Udp::Api::Endpoint{"127.0.0.1", 9000},
            .Payload = {std::byte{0x01}, std::byte{0x02}}};
        Api::Input::OperatorCommand command{};
        command.LeaseId = Lease::Api::LeaseId{"lease-1"};

        EXPECT_CALL(receiver, TryReceive())
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(datagram)))
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(
                std::optional<::PiSubmarine::Udp::Api::Datagram>{std::nullopt})));
        EXPECT_CALL(deserializer, Deserialize(testing::ElementsAre(std::byte{0x01}, std::byte{0x02})))
            .WillOnce(Return(Error::Api::Result<Api::Input::OperatorCommand>(command)));
        EXPECT_CALL(sink, Submit(command))
            .WillOnce(Return(Error::Api::Result<void>{}));

        server.Tick(
            std::chrono::nanoseconds(std::chrono::milliseconds(100)),
            std::chrono::nanoseconds(std::chrono::milliseconds(10)));
    }

    TEST(ServerTest, TickIgnoresDatagramsThatFailToDeserialize)
    {
        StrictMock<Api::Input::ISinkMock> sink;
        StrictMock<::PiSubmarine::Control::IDeserializerMock> deserializer;
        StrictMock<::PiSubmarine::Udp::Api::IReceiverMock> receiver;

        Server server(sink, deserializer, receiver);

        const ::PiSubmarine::Udp::Api::Datagram datagram{
            .Peer = ::PiSubmarine::Udp::Api::Endpoint{"127.0.0.1", 9000},
            .Payload = {std::byte{0xAA}}};

        EXPECT_CALL(receiver, TryReceive())
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(datagram)))
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(
                std::optional<::PiSubmarine::Udp::Api::Datagram>{std::nullopt})));
        EXPECT_CALL(deserializer, Deserialize(testing::ElementsAre(std::byte{0xAA})))
            .WillOnce(Return(std::unexpected(
                Error::Api::MakeError(Error::Api::ErrorCondition::ContractError))));

        server.Tick(
            std::chrono::nanoseconds(std::chrono::milliseconds(100)),
            std::chrono::nanoseconds(std::chrono::milliseconds(10)));
    }

    TEST(ServerTest, TickContinuesAfterRejectedCommand)
    {
        StrictMock<Api::Input::ISinkMock> sink;
        StrictMock<::PiSubmarine::Control::IDeserializerMock> deserializer;
        StrictMock<::PiSubmarine::Udp::Api::IReceiverMock> receiver;

        Server server(sink, deserializer, receiver);

        const ::PiSubmarine::Udp::Api::Datagram firstDatagram{
            .Peer = ::PiSubmarine::Udp::Api::Endpoint{"127.0.0.1", 9000},
            .Payload = {std::byte{0x01}}};
        const ::PiSubmarine::Udp::Api::Datagram secondDatagram{
            .Peer = ::PiSubmarine::Udp::Api::Endpoint{"127.0.0.1", 9000},
            .Payload = {std::byte{0x02}}};

        Api::Input::OperatorCommand firstCommand{};
        firstCommand.LeaseId = Lease::Api::LeaseId{"lease-1"};
        Api::Input::OperatorCommand secondCommand{};
        secondCommand.LeaseId = Lease::Api::LeaseId{"lease-2"};

        EXPECT_CALL(receiver, TryReceive())
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(firstDatagram)))
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(secondDatagram)))
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(
                std::optional<::PiSubmarine::Udp::Api::Datagram>{std::nullopt})));
        EXPECT_CALL(deserializer, Deserialize(testing::ElementsAre(std::byte{0x01})))
            .WillOnce(Return(Error::Api::Result<Api::Input::OperatorCommand>(firstCommand)));
        EXPECT_CALL(deserializer, Deserialize(testing::ElementsAre(std::byte{0x02})))
            .WillOnce(Return(Error::Api::Result<Api::Input::OperatorCommand>(secondCommand)));
        EXPECT_CALL(sink, Submit(firstCommand))
            .WillOnce(Return(std::unexpected(
                Error::Api::MakeError(Error::Api::ErrorCondition::CommunicationError))));
        EXPECT_CALL(sink, Submit(secondCommand))
            .WillOnce(Return(Error::Api::Result<void>{}));

        server.Tick(
            std::chrono::nanoseconds(std::chrono::milliseconds(100)),
            std::chrono::nanoseconds(std::chrono::milliseconds(10)));
    }
}
