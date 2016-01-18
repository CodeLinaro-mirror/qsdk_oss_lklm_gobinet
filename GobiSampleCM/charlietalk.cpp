/*====================================================================*
 *
 *   FILE:
 *     charlietalk.cpp
 *
 *   DESCRIPTION:
 *     QTI QMI connection manager;
 *
 *
 *   Copyright (c) 2015, The Linux Foundation. All rights reserved.
 *
 *   Redistribution and use in source and binary forms, with or without
 *   modification, are permitted provided that the following conditions are met:
 *
 *   *  Redistributions of source code must retain the above copyright
 *      notice, this list of conditions and the following disclaimer.
 *
 *   *  Redistributions in binary form must reproduce the above copyright
 *      notice, this list of conditions and the following disclaimer in the
 *      documentation and/or other materials provided with the distribution.
 *
 *   *  Neither the name of The Linux Foundation nor the names of its
 *      contributors may be used to endorse or promote products derived from
 *      this software without specific prior written permission.
 *
 *   THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 *   AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *   IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 *   ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 *   LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 *   CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 *   SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *   INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 *   CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 *   ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 *   POSSIBILITY OF SUCH DAMAGE.
 *
 *--------------------------------------------------------------------*/

/*====================================================================*
 * Include files;
 *--------------------------------------------------------------------*/

#include "charlietalk.h"
#include "charlietalkError.h"
#include "Gobi3000Translation.h"

/*====================================================================*
 *   program global variables;
 *--------------------------------------------------------------------*/

GOBIHANDLE handle;
ULONG SessionID = 0xFFFFFFFF; // Assume failure initially
ULONG FailureCode = 0xFFFFFFFF;

/*===========================================================================
METHOD:
   Disconnect (Public Method)

DESCRIPTION:
   Terminates the charlietalkd gracefully after proper clean up
===========================================================================*/

void Disconnect(int signal_number)
{
   ULONG status;
   BYTE inputMessage[MAX_LENGTH];
   ULONG inputLength = MAX_LENGTH;

   status = PackStopDataSession(&inputLength, inputMessage, SessionID);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return;
   }

   status = WDSStopNetworkInterface(handle, TIMEOUT, inputLength, inputMessage, 0, 0);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return;
   }

   syslog(LOG_INFO, "Session stopped with session id : %lu\n", SessionID);
   status = GobiDisconnect(handle);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return;
   }
   syslog(LOG_INFO, "Charlietalk stopped");
   closelog();
   exit(0);
}

/*===========================================================================
METHOD:
   signal_setup (Public Method)

DESCRIPTION:
   Register function pointers for handling corresponding signals
===========================================================================*/

void signal_setup()
{
   signal(SIGTERM, Disconnect);
   signal(SIGINT, Disconnect);
}

/*===========================================================================
METHOD:
   qmux_fill_buffer (Public Method)

DESCRIPTION:
   Fills the buffer values before calling WDSMuxBinding

RETURN VALUE:
   ULONG      -      Error code
===========================================================================*/

ULONG qmux_fill_buffer(ULONG *buffer_length, UINT8 *buffer, size_t buffer_size)
{
   if(buffer_size < MUX_BUFFER_SIZE)
      return eGOBI_ERR_BUFFER_SZ;

   *buffer_length = MUX_BUFFER_SIZE;
   *((UINT8  *)(buffer)) = PERIPHERAL_END_POINT_TYPE;
   *((UINT16 *)(buffer + 1)) = PERIPHERAL_END_POINT_LENGTH;
   *((UINT32 *)(buffer + 3)) = PERIPHERAL_END_POINT_VALUE;
   *((UINT32 *)(buffer + 7)) = PERIPHERAL_INTERFACE_NUM;
   *((UINT8  *)(buffer + 11)) = MUX_ID_TYPE;
   *((UINT16 *)(buffer + 12)) = MUX_ID_LENGTH;
   *((UINT8  *)(buffer + 14)) = MUX_ID_VALUE;
   *((UINT8  *)(buffer + 15)) = CLIENT_TYPE;
   *((UINT16 *)(buffer + 16)) = CLIENT_LENGTH;
   *((UINT32 *)(buffer + 18)) = CLIENT_VALUE;
   return eGOBI_ERR_NONE;
}


/*===========================================================================
METHOD:
   GetRFInfoDetails (Public Method)

DESCRIPTION:
   Retrieve and parse the RF Band details such as RF Interface, Band and Channel

RETURN VALUE:
   ULONG      -      Error code
===========================================================================*/

ULONG GetRFInfoDetails(ULONG *rf_interface, ULONG *band, ULONG *channel)
{
   BYTE inputMessage [MAX_LENGTH];
   ULONG inputLength = MAX_LENGTH;
   ULONG instancelist [MAX_INSTANCES] = { 0 };
   ULONG * instanceitem = instancelist;
   ULONG instances = MAX_INSTANCES;
   ULONG status;

   status = NASGetRFInfo (handle, TIMEOUT, 0, 0, &inputLength, inputMessage);
   if(status != eGOBI_ERR_NONE)
   {
      return status;
   }

   status = ParseGetRFInfo (inputLength, inputMessage, (BYTE *)(&instances), (BYTE *)(instancelist));
   if(status != eGOBI_ERR_NONE)
   {
      return status;
   }
   if(instances < 1)
   {
      syslog(LOG_ERR, "Invalid number of instances");
      return -1;
   }
   *rf_interface = *instanceitem++;
   *band = *instanceitem++;
   *channel = *instanceitem;

   return eGOBI_ERR_NONE;
}

/*====================================================================*
 *
 *   int main (int argc, char * argv []);
 *
 *
 *--------------------------------------------------------------------*/

int main (int argc, char * argv [])

{
   const char * device = GOBI_DEVICENAME;
   char command[MAX_LENGTH];
   BYTE inputMessage [MAX_LENGTH], outputMessage[MAX_LENGTH];
   ULONG inputLength = MAX_LENGTH, outputLength = MAX_LENGTH;
   ULONG ipAddress = 0, subnetMask = 0, gateway = 0, dns1 = 0, dns2 = 0;
   ULONG rf_interface, band, channel;
   ULONG status = 0;
   ULONG services_count = 3;
   ULONG services [] =
   {
      QMIWDS,
      QMIDMS,
      QMINAS
   };

   // Logging
   openlog("charlietalkd", LOG_PID, LOG_DAEMON);
   syslog(LOG_INFO, "Charlietalkd started\n");

   // Register to handle signals
   signal_setup();

   // Connecting to Gobi device
   status = GobiConnect(device, &services_count, services, &handle);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }

   //Fill up qmux buffer
   status = qmux_fill_buffer(&inputLength, inputMessage, sizeof(inputMessage));
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }

   // Binding the qmux port
   status = WDSMuxBinding(handle, TIMEOUT, inputLength, &inputMessage[0], &outputLength, outputMessage);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }

   // Starting Network Interface
   outputLength = sizeof(outputMessage);
   status = WDSStartNetworkInterface (handle, TIMEOUT, 0, 0, &outputLength, outputMessage);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }

   // Parse data session and get session ID
   status = ParseStartDataSession( outputLength, outputMessage, &SessionID, &FailureCode);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }

   syslog(LOG_INFO, "Session started with session id : %lu\n", SessionID);

   //Get IP Address
   outputLength = sizeof(outputMessage);
   status = PackGetIPAddress(&inputLength, inputMessage);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }

   //Get Current WDS Settings
   status = WDSGetCurrentSettings(handle, TIMEOUT, inputLength, &inputMessage[0], &outputLength, outputMessage);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }

   //Parse IP Address
   status = ParseGetIPAddress(outputLength, outputMessage, &ipAddress);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }
   sprintf(command,"%lu.%lu.%lu.%lu", EXTRACT_BYTE(ipAddress,3), EXTRACT_BYTE(ipAddress,2), \
   EXTRACT_BYTE(ipAddress,1), EXTRACT_BYTE(ipAddress, 0));
   syslog(LOG_INFO, "IPAddress : %s", command);
   memset(command, 0, sizeof(command));

   //Parse Subnet mask
   status = ParseGetSubnetMask(outputLength, outputMessage, &subnetMask);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }
   sprintf(command,"%lu.%lu.%lu.%lu", EXTRACT_BYTE(subnetMask,3), EXTRACT_BYTE(subnetMask,2), \
   EXTRACT_BYTE(subnetMask,1), EXTRACT_BYTE(subnetMask,0));
   syslog(LOG_INFO, "SubnetMask : %s", command);
   memset(command, 0, sizeof(command));

   //Parse Gateway
   status = ParseGetGateway(outputLength, outputMessage, &gateway);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }
   sprintf(command,"%lu.%lu.%lu.%lu", EXTRACT_BYTE(gateway,3), EXTRACT_BYTE(gateway,2), \
   EXTRACT_BYTE(gateway,1), EXTRACT_BYTE(gateway,0));
   syslog(LOG_INFO, "Gateway : %s", command);
   memset(command, 0, sizeof(command));

   //Parse primary and secondary DNS
   status = ParseGetDNSSettings(outputLength, outputMessage, &dns1, &dns2);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }
   sprintf(command,"%lu.%lu.%lu.%lu", EXTRACT_BYTE(dns2,3), EXTRACT_BYTE(dns2,2), \
   EXTRACT_BYTE(dns2,1), EXTRACT_BYTE(dns2,0));
   syslog(LOG_INFO, "Secondary dns : %s", command);
   memset(command, 0,sizeof(command));
   sprintf(command,"%lu.%lu.%lu.%lu", EXTRACT_BYTE(dns1,3), EXTRACT_BYTE(dns1,2), \
   EXTRACT_BYTE(dns1,1), EXTRACT_BYTE(dns1,0));
   syslog(LOG_INFO, "Primary dns : %s\n", command);
   memset(command, 0, sizeof(command));

   // Parse RFInfo details
   status = GetRFInfoDetails(&rf_interface, &band, &channel);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return -1;
   }
   syslog(LOG_INFO, "RF Interface : %lu", rf_interface);
   syslog(LOG_INFO, "Active Band : %lu", band);
   syslog(LOG_INFO, "Active Channel : %lu", channel);

   while (1)
   {
      sleep(1);
   }
}
