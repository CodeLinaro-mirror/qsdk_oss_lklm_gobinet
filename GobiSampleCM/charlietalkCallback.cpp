/*====================================================================*
 *
 *   FILE:
 *     charlietalkCallback.cpp
 *
 *   DESCRIPTION:
 *     contains the implementation of each charlietalk CM callback function;
 *
 *
 *   Copyright (c) 2016, The Linux Foundation. All rights reserved.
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
 * system header files;
 *--------------------------------------------------------------------*/

#include <syslog.h>

/*====================================================================*
 * custom header files;
 *--------------------------------------------------------------------*/
#include "charlietalkError.h"
#include "charlietalk.h"
#include "charlietalkCallback.h"
#include "Gobi3000Translation.h"
#include "GobiConnectionMgmtAPIEnums.h"

/*====================================================================*
 * program variables;
 *--------------------------------------------------------------------*/

extern GOBIHANDLE handle;

/*===========================================================================
METHOD:
   SetNASEventReportCB (Public Method)

DESCRIPTION:
   Calls NASSetEventReport/SetGenericCallback

PARAMETERS:
   pCallback      [ I ] - Callback function pointer
   thresholdsSize [ I ] - Threshold size
   pThresholds    [ I ] - Array of thresholds

RETURN VALUE:
   ULONG
===========================================================================*/

ULONG SetNASEventReportCB(
   tFNGenericCallback         pCallback,
   BYTE                       thresholdsSize,
   INT8 *                     pThresholds )
{
   /* Set NAS event report callback request? */
   ULONG status = eGOBI_ERR_GENERAL;
   if ( (handle == 0)
   ||   (thresholdsSize > 0 && pThresholds == 0) )
   {
      return status;
   }

   /* Configure the QMI service */
   UINT8 req[1024] = { 0 };
   UINT8 * pData = (UINT8 *)&req[0];

   sQMIRawContentHeader * pTLV = (sQMIRawContentHeader *)pData;
   pTLV->mTypeID = 0x10;
   pTLV->mLength = (UINT16)sizeof( sNASSetEventReportRequest_SignalIndicator );
   pTLV->mLength += (UINT16)thresholdsSize;
   pData += sizeof( sQMIRawContentHeader );

   sNASSetEventReportRequest_SignalIndicator * pSI =
      (sNASSetEventReportRequest_SignalIndicator *)pData;
   pSI->mReportSignalStrength = 0;
   pSI->mNumberOfThresholds = thresholdsSize;
   pData += sizeof( sNASSetEventReportRequest_SignalIndicator );

   for (UINT8 i = 0; i < thresholdsSize; i++)
   {
      INT8 * pThresh = (INT8 *)pData;
      *pThresh = pThresholds[i];
      pData++;
   }

   sQMIRawContentHeader * pTLV1 = (sQMIRawContentHeader *)pData;
   pTLV1->mTypeID = 0x11;
   pTLV1->mLength = (UINT16)sizeof( sNASSetEventReportRequest_RFIndicator );
   pData += sizeof( sQMIRawContentHeader );

   sNASSetEventReportRequest_RFIndicator * pRFI =
      (sNASSetEventReportRequest_RFIndicator *)pData;
   pRFI->mReportRFInfo = 1;
   pData += sizeof( sNASSetEventReportRequest_RFIndicator);

   ULONG li = (ULONG)pData - (ULONG)&req[0];
   status = NASSetEventReport( handle, 2000, li, &req[0], 0, 0 );
   if (status != 0)
   {
      return status;
   }

   /* Configure the callback with the API */
   status = SetGenericCallback( handle, 3, 2, pCallback );
   return status;
}


/*===========================================================================
METHOD:
   ChannelChangeCallback (Public method)

DESCRIPTION:
   callback function gets called when there is RF band details changes
===========================================================================*/

void ChannelChangeCallback(
   ULONG                         svcID,
   ULONG                         msgID,
   GOBIHANDLE                    /* handle */,
   ULONG                         outLen,
   const BYTE *                  pOut )
{
   ULONG rf_interface, band, channel, status, low_channel, high_channel;
   FILE *inputFile = NULL;
   char wifi_buffer[MAX_LENGTH], wifi_channel[MAX_LENGTH], *tmp = NULL;
   int channel_list[MAX_LENGTH], count;

   status = GetRFInfoDetails(&rf_interface, &band, &channel);
   if(status != eGOBI_ERR_NONE)
   {
      syslog(LOG_ERR, "%s : %lu\n", (char *) errorMessage(status), status);
      return;
   }

   syslog(LOG_INFO, "RF Interface : %lu", rf_interface);
   syslog(LOG_INFO, "Active Band : %lu", band);
   syslog(LOG_INFO, "Active Channel : %lu", channel);

   /* Check the LTE band which has chance to co-exist with WiFi */
   if(band != eQMINASBandClasses_EUTRABand7)
   {
      return;
   }

   inputFile = fopen ("/usr/lib/charlietalk/lte_channel_table.txt","r");
   if(inputFile == NULL)
   {
      syslog(LOG_ERR, "lte_channel_table.txt : %s", strerror(errno));
      return;
   }

   while(fgets(wifi_buffer, MAX_LENGTH, inputFile) != NULL)
   {
      if(*wifi_buffer == '#') /* Skip comment lines */
      {
         continue;
      }

      if(sscanf(wifi_buffer,"%lu %lu %s", &low_channel, &high_channel, wifi_channel) != 3)
      {
         syslog(LOG_ERR, "lte_channel_table.txt: %s invalid table entry", wifi_buffer);
         return;
      }

      strtok(wifi_channel, "\n");
      if(channel >= low_channel && channel <= high_channel)
      {
         tmp = wifi_channel;
         count = 0;

         /* Converting channel from string format to array of integers */
         while(*tmp != '\0')
         {
            channel_list[count++] = strtoul(tmp, &tmp, 10);
            if(*tmp != ',' && !*tmp)
            {
               /* Need to implement function calls to block WiFi channels i.e channel_list */
               break;
            }
            tmp++;        /* skip comma character */
         }
      }
   }
   fclose(inputFile);
}
