#include <iostream>
#include <vector>
#include <string>

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/internet-apps-module.h"
#include "ns3/csma-module.h"
#include "ns3/netanim-module.h"
#include "ns3/applications-module.h"
#include "ns3/mobility-module.h"

using namespace ns3;

constexpr uint32_t NUM_SUBNETS = 5;
constexpr uint32_t NUM_HOSTS = 10;

int main(int argc, char* argv[])
{
    CommandLine cmd(__FILE__);
    cmd.Parse(argc, argv);

    // Enable packet metadata globally BEFORE creating packets/apps for NetAnim
    PacketMetadata::Enable();

    // 1. Initialize Core Router Architecture
    NodeContainer routerNode;
    routerNode.Create(1);

    InternetStackHelper internetStack;
    internetStack.Install(routerNode);

    Ptr<Ipv4> routerIpv4 = routerNode.Get(0)->GetObject<Ipv4>();
    routerIpv4->SetAttribute("IpForward", BooleanValue(true));

    // 2. Configure Global Mobility for Router
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");

    Ptr<ListPositionAllocator> routerPosition = CreateObject<ListPositionAllocator>();
    routerPosition->Add(Vector(50.0, 120.0, 0.0));
    mobility.SetPositionAllocator(routerPosition);
    mobility.Install(routerNode);

    // 3. Configure Physical Layer Media
    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", StringValue("100Mbps"));
    csma.SetChannelAttribute("Delay", TimeValue(NanoSeconds(6560)));

    Ipv4AddressHelper addressAllocator;
    const Ipv4Mask subnetMask("255.255.255.240"); // /28 subnet (14 usable hosts)

    std::vector<NodeContainer> subnetHosts(NUM_SUBNETS);
    std::vector<Ipv4InterfaceContainer> interfaces(NUM_SUBNETS);
    Ipv4StaticRoutingHelper staticRoutingHelper;

    // 4. Construct Topologies
    for (uint32_t subnetIdx = 0; subnetIdx < NUM_SUBNETS; ++subnetIdx)
    {
        NodeContainer& currentSubnet = subnetHosts[subnetIdx];
        currentSubnet.Create(NUM_HOSTS);
        internetStack.Install(currentSubnet);

        // Build localized bus topology segment (Router + local hosts)
        NodeContainer localNetwork;
        localNetwork.Add(routerNode.Get(0));
        localNetwork.Add(currentSubnet);

        NetDeviceContainer netDevices = csma.Install(localNetwork);

        std::string baseIp = "192.168.72." + std::to_string(subnetIdx * 16);
        addressAllocator.SetBase(baseIp.c_str(), subnetMask);
        interfaces[subnetIdx] = addressAllocator.Assign(netDevices);

        // Set Default Gateway on each host pointing to the Router's subnet IP
        Ipv4Address routerGateway = interfaces[subnetIdx].GetAddress(0);
        for (uint32_t hostIdx = 0; hostIdx < NUM_HOSTS; ++hostIdx)
        {
            Ptr<Ipv4> hostIpv4 = currentSubnet.Get(hostIdx)->GetObject<Ipv4>();
            Ptr<Ipv4StaticRouting> hostStaticRouting = staticRoutingHelper.GetStaticRouting(hostIpv4);
            
            // Dynamically fetch the interface index for the CSMA device
            uint32_t ifIndex = hostIpv4->GetInterfaceForDevice(netDevices.Get(hostIdx + 1));
            hostStaticRouting->SetDefaultRoute(routerGateway, ifIndex);
        }

        // Set Host Topology Grid Coordinates
        Ptr<ListPositionAllocator> hostPositions = CreateObject<ListPositionAllocator>();
        for (uint32_t hostIdx = 0; hostIdx < NUM_HOSTS; ++hostIdx)
        {
            hostPositions->Add(Vector(150.0 + (hostIdx * 20.0), (subnetIdx + 1) * 40.0, 0.0));
        }
        mobility.SetPositionAllocator(hostPositions);
        mobility.Install(currentSubnet);
    }

    // 5. Deploy Network Testing Applications (Ping Subnet 0 Host 0 -> Subnet 4 Host 0)
    // Index 0 in interfaces[4] is the Router; Index 1 is Host 0 of Subnet 4
    const Ipv4Address destinationIp = interfaces[4].GetAddress(1);

    // NOTE: If using ns-3.37 or older, replace PingHelper with V4PingHelper
    // and replace "VerboseMode" with "Verbose"
    PingHelper pingApp(destinationIp);
    pingApp.SetAttribute("Interval", TimeValue(Seconds(1.0)));
    pingApp.SetAttribute("Count", UintegerValue(5));
    pingApp.SetAttribute("VerboseMode", EnumValue(Ping::VerboseMode::VERBOSE));

    ApplicationContainer appContainer = pingApp.Install(subnetHosts[0].Get(0));
    appContainer.Start(Seconds(1.0));
    appContainer.Stop(Seconds(10.0));

    // 6. Initialize NetAnim Visualizer Configuration
    AnimationInterface visualizer("five_subnets.xml");
    visualizer.EnablePacketMetadata(true);
    visualizer.UpdateNodeDescription(routerNode.Get(0), "MainRouter");
    visualizer.UpdateNodeColor(routerNode.Get(0), 255, 0, 0);
    visualizer.UpdateNodeSize(routerNode.Get(0), 10.0, 10.0);

    for (uint32_t subnetIdx = 0; subnetIdx < NUM_SUBNETS; ++subnetIdx)
    {
        const uint8_t blueGradient = static_cast<uint8_t>(255 - (subnetIdx * 40));

        for (uint32_t hostIdx = 0; hostIdx < NUM_HOSTS; ++hostIdx)
        {
            Ptr<Node> currentHost = subnetHosts[subnetIdx].Get(hostIdx);
            std::string hostLabel = "S" + std::to_string(subnetIdx) + "-H" + std::to_string(hostIdx);
            visualizer.UpdateNodeDescription(currentHost, hostLabel);
            visualizer.UpdateNodeColor(currentHost, 0, 0, blueGradient);
            visualizer.UpdateNodeSize(currentHost, 5.0, 5.0);
        }
    }

    // 7. Execute Discrete Event Simulation Engine
    Simulator::Stop(Seconds(11.0));
    Simulator::Run();
    Simulator::Destroy();

    return 0;
}
