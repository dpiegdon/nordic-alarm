
#include <queue>
#include <cstdio>
#include <strings.h>

#include "nrf_802154.h"
#include "nrfx_clock.h"



static volatile bool m_tx_done;
static volatile bool m_tx_failed;
static volatile nrf_802154_tx_error_t m_tx_errorcode;

#define MAX_MESSAGE_SIZE 17


void nrf_802154_transmitted(const uint8_t * p_frame, uint8_t * p_ack, uint8_t length, int8_t power, uint8_t lqi)
{
	(void) p_frame;
	(void) length;
	(void) power;
	(void) lqi;

	m_tx_done = true;

	if (p_ack != NULL)
	{
		nrf_802154_buffer_free(p_ack);
	}
}



void nrf_802154_transmit_failed(const uint8_t * p_frame, nrf_802154_tx_error_t error)
{
	(void) p_frame;

	m_tx_failed = true;
	m_tx_errorcode = error;
}



struct receivedPacket {
	uint8_t * data;
	uint8_t length;
	int8_t power;
	uint8_t lqi;
};

static std::queue<struct receivedPacket> * receivedPackets = NULL;

void nrf_802154_received(uint8_t * data, uint8_t length, int8_t power, uint8_t lqi)
{
	struct receivedPacket rx;

	if(NULL == receivedPackets)
		receivedPackets = new std::queue<struct receivedPacket>;

	rx.data = data;
	rx.length = length;
	rx.power = power;
	rx.lqi = lqi;

	receivedPackets->push(rx);
}

void printReceived(void)
{
	if(NULL == receivedPackets)
		return;

	while(!receivedPackets->empty()) {
		struct receivedPacket & rx = receivedPackets->front();
		printf("RX: rssi %-3d lqi %3u\r\n", int(rx.power), unsigned(rx.lqi));
		nrf_802154_buffer_free(rx.data);
		receivedPackets->pop();
	}
}

const uint8_t pan_id[]           = {0xd0, 0x0f};
const uint8_t short_address[]    = {'t', 'w'};


void initRadio(void)
{
	const bool promisc = false;
	const uint8_t channel = 23; // centered at 2465MHz

	nrf_802154_init();
	nrf_802154_short_address_set(short_address);
	nrf_802154_extended_address_set((uint8_t*)NRF_FICR->DEVICEID);
	nrf_802154_pan_id_set(pan_id);
	if(promisc)
		nrf_802154_promiscuous_set(true);
	nrf_802154_tx_power_set(8);
	nrf_802154_channel_set(channel);
	nrf_802154_receive();
}



static void init_packet(uint8_t message[MAX_MESSAGE_SIZE])
{
	bzero(message, MAX_MESSAGE_SIZE);

	// frame header:
	message[0] = 0x41;		// FCF, valued 0x9841
	message[1] = 0x98;		// == 1001.1000.0100.0001
					//                    \\\_Data frame
					//                  .\_Security off
					//                 \_No more frames
					//                \_no ACK wanted
					//               \_PAN ID compressed
					//             .\_reserved
					//           \\_reserved
					//        .\\_DST address is short
					//      \\_IEEE802.15.4 frame
					//    \\_SRC address is short
					//
	message[2] = 0xff;		// sequence number -- filled in later
	message[3] = pan_id[0];		// PAN ID
	message[4] = pan_id[1];
	message[5] = short_address[0];	// short DST addr
	message[6] = short_address[1];
	message[7] = 0;			// short SRC addr
	message[8] = 0;
	// end of header
}

static uint32_t packet_id = 0;

bool transmit(void)
{
	uint8_t message[MAX_MESSAGE_SIZE];

	init_packet(message);

	// set payload:
	message[2] = packet_id&0xff; // sequence number in header
	// custom fields:
	*(uint32_t*)&message[ 9] = packet_id; // packet id

	m_tx_done = false;
	m_tx_failed = false;

	unsigned delay_loops = 0;

	if(nrf_802154_transmit(message, sizeof(message), true)) {
		while(!m_tx_done && !m_tx_failed && (delay_loops < 4)) {
			nrfx_coredep_delay_us(1000);
			++delay_loops;
		}
		if(m_tx_done) {
			packet_id++;
			return true;
		}
	}

	return false;
}

