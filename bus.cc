#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/csma-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/netanim-module.h"
#include "ns3/network-module.h"

#include <string>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("BusTopologyWithNetAnim");

int
main(int argc, char* argv[])
{
    uint32_t totalNodes = 4;
    uint32_t maxPackets = 3;
    double intervalSec = 1.0;
    bool enablePcap = false;

    CommandLine cmd(__FILE__);
    cmd.AddValue("totalNodes", "Number of nodes on the CSMA bus (2-254)", totalNodes);
    cmd.AddValue("maxPackets", "Number of packets each client sends", maxPackets);
    cmd.AddValue("intervalSec", "Interval between packets in seconds", intervalSec);
    cmd.AddValue("enablePcap", "Enable PCAP trace file generation", enablePcap);
    cmd.Parse(argc, argv);

    if (totalNodes < 2 || totalNodes > 254)
    {
        NS_FATAL_ERROR("totalNodes must be between 2 and 254 for a /24 subnet.");
    }
    if (maxPackets == 0)
    {
        NS_FATAL_ERROR("maxPackets must be at least 1.");
    }
    if (intervalSec <= 0.0)
    {
        NS_FATAL_ERROR("intervalSec must be greater than 0.");
    }

    LogComponentEnable("UdpEchoClientApplication", LOG_LEVEL_INFO);
    LogComponentEnable("UdpEchoServerApplication", LOG_LEVEL_INFO);

    // 1. Create nodes for the CSMA bus topology
    NodeContainer nodes;
    nodes.Create(totalNodes);

    // 2. Configure CSMA channel attributes
    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", StringValue("10Mbps"));
    csma.SetChannelAttribute("Delay", TimeValue(NanoSeconds(6560)));

    NetDeviceContainer devices = csma.Install(nodes);

    // 3. Install Internet stack and assign IPv4 addresses
    InternetStackHelper stack;
    stack.Install(nodes);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign(devices);

    // 4. Calculate safe stop times with buffer scaled to node count
    double lastClientStart = 1.0 + (0.2 * static_cast<double>(totalNodes - 1));
    double clientDuration = static_cast<double>(maxPackets - 1) * intervalSec;
    double drainBuffer = 2.0 + (0.05 * static_cast<double>(totalNodes));
    double appStopTime = lastClientStart + clientDuration + drainBuffer;
    double simStopTime = appStopTime + 1.0;

    // 5. Setup UDP Echo Server on Node 0 (10.1.1.1)
    uint16_t port = 9;
    UdpEchoServerHelper echoServer(port);
    ApplicationContainer serverApp = echoServer.Install(nodes.Get(0));
    serverApp.Start(Seconds(0.5));
    serverApp.Stop(Seconds(appStopTime));

    // 6. Setup UDP Echo Clients on Nodes 1 .. totalNodes-1
    for (uint32_t i = 1; i < totalNodes; ++i)
    {
        UdpEchoClientHelper echoClient(interfaces.GetAddress(0), port);
        echoClient.SetAttribute("MaxPackets", UintegerValue(maxPackets));
        echoClient.SetAttribute("Interval", TimeValue(Seconds(intervalSec)));
        echoClient.SetAttribute("PacketSize", UintegerValue(1024));

        ApplicationContainer clientApp = echoClient.Install(nodes.Get(i));
        // Stagger by 0.2s instead of 1.0s so high node counts finish quickly
        clientApp.Start(Seconds(1.0 + (0.2 * static_cast<double>(i))));
        clientApp.Stop(Seconds(appStopTime));
    }

    // 7. Configure Mobility Model with explicit bus-line coordinates
    double xStart = 10.0;
    double yPos = 30.0;
    double nodeSpacing = 20.0;

    Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();
    for (uint32_t i = 0; i < totalNodes; ++i)
    {
        double xPos = xStart + (static_cast<double>(i) * nodeSpacing);
        positionAlloc->Add(Vector(xPos, yPos, 0.0));
    }

    MobilityHelper mobility;
    mobility.SetPositionAllocator(positionAlloc);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(nodes);

    // 8. Configure NetAnim visualization
    AnimationInterface anim("bus-topology.xml");
    anim.SetMaxPktsPerTraceFile(500000);
    anim.EnablePacketMetadata(true);

    // Schedule visual properties at t=0.0s so NetAnim applies them reliably
    Simulator::Schedule(Seconds(0.0), [&anim, &nodes, totalNodes]() {
        for (uint32_t i = 0; i < totalNodes; ++i)
        {
            uint32_t nodeId = nodes.Get(i)->GetId();
            anim.UpdateNodeSize(nodeId, 5.0, 5.0);

            if (i == 0)
            {
                anim.UpdateNodeDescription(nodeId, "Server");
                anim.UpdateNodeColor(nodeId, 255, 0, 0);
            }
            else
            {
                anim.UpdateNodeDescription(nodeId, "Client " + std::to_string(i));
                anim.UpdateNodeColor(nodeId, 0, 0, 255);
            }
        }
    });

    // Optional PCAP tracing for Wireshark analysis
    if (enablePcap)
    {
        csma.EnablePcapAll("bus-topology", false);
    }

    // 9. Run simulation
    Simulator::Stop(Seconds(simStopTime));
    Simulator::Run();
    Simulator::Destroy();

    return 0;
}
