#ifndef DIRCONLOOPBACKTESTSUITE_H
#define DIRCONLOOPBACKTESTSUITE_H

#include "gtest/gtest.h"

class DirconLoopbackTestSuite : public testing::Test {
public:
    void test_fakebike_dircon_server_accepts_wahoodirconbike_client();
    void test_faketreadmill_dircon_server_accepts_wahoodircontreadmill_client();
    void test_wahoodircontreadmill_creates_virtual_treadmill_when_enabled();
    void test_wahoodirconbike_creates_virtual_bike_when_enabled();
    void test_two_fakebike_dircon_servers_accept_two_wahoodirconbike_clients();
    void test_clients_skip_a_packet_they_do_not_accept();
    void test_stopped_discovery_ignores_a_late_service();
    void test_chosen_machine_is_connected_during_the_bluetooth_search(bool treadmill);
    void test_client_waits_for_a_machine_that_is_still_starting(bool treadmill);
};

TEST_F(DirconLoopbackTestSuite, FakeBikeDirconServerAcceptsWahooDirconBikeClient) {
    this->test_fakebike_dircon_server_accepts_wahoodirconbike_client();
}

TEST_F(DirconLoopbackTestSuite, FakeTreadmillDirconServerAcceptsWahooDirconTreadmillClient) {
    this->test_faketreadmill_dircon_server_accepts_wahoodircontreadmill_client();
}

TEST_F(DirconLoopbackTestSuite, DirconTreadmillCreatesVirtualTreadmillWhenEnabled) {
    this->test_wahoodircontreadmill_creates_virtual_treadmill_when_enabled();
}

TEST_F(DirconLoopbackTestSuite, DirconBikeCreatesVirtualBikeWhenEnabled) {
    this->test_wahoodirconbike_creates_virtual_bike_when_enabled();
}

TEST_F(DirconLoopbackTestSuite, TwoFakeBikeDirconServersAcceptTwoWahooDirconBikeClients) {
    this->test_two_fakebike_dircon_servers_accept_two_wahoodirconbike_clients();
}

TEST_F(DirconLoopbackTestSuite, ClientsSkipAPacketTheyDoNotAccept) {
    this->test_clients_skip_a_packet_they_do_not_accept();
}

TEST_F(DirconLoopbackTestSuite, StoppedDiscoveryIgnoresALateService) {
    this->test_stopped_discovery_ignores_a_late_service();
}

TEST_F(DirconLoopbackTestSuite, ChosenBikeIsConnectedDuringTheBluetoothSearch) {
    this->test_chosen_machine_is_connected_during_the_bluetooth_search(false);
}

TEST_F(DirconLoopbackTestSuite, ChosenTreadmillIsConnectedDuringTheBluetoothSearch) {
    this->test_chosen_machine_is_connected_during_the_bluetooth_search(true);
}

TEST_F(DirconLoopbackTestSuite, BikeThatIsStillStartingIsConnected) {
    this->test_client_waits_for_a_machine_that_is_still_starting(false);
}

TEST_F(DirconLoopbackTestSuite, TreadmillThatIsStillStartingIsConnected) {
    this->test_client_waits_for_a_machine_that_is_still_starting(true);
}

#endif // DIRCONLOOPBACKTESTSUITE_H
