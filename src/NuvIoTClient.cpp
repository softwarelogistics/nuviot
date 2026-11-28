#include "NuvIoTClient.h"

#include <Arduino.h>

NuvIoTClient *nuviotClient;

/*void SimMQTT_Callback(String msg)
{
    if (state.getVerboseLogging())
    {
        if (m_lastMsg != msg)
        {
            Serial.println(msg);
#ifdef LCD_DISPLAY
            m_display->clearBuffer(0xFFFFFF);
            m_display->println(msg);
            m_display->sendBuffer();
#endif
        }
    }

    m_lastMsg = msg;
}*/

void messagePublished_CallBack(String topic, unsigned char *payload, size_t length)
{
    nuviotClient->messagePublished(topic, payload, length);
}

#ifdef LCD_DISPLAY
NuvIoTClient::NuvIoTClient(SIMModem *modem, WiFiConnectionHelper *wifiConnectionHelper, MQTT *cellMqtt, NuvIoTMQTT *wifiMqtt, Console *console, Display *display, LedManager *ledManager, NuvIoTState *state, SysConfig *sysConfig, OtaServices *ota, Hal *hal)
{
    m_modem = modem;
    m_display = display;
    m_ledManager = ledManager;
    m_hal = hal;
    m_console = console;
    m_state = state;
    m_ota = ota;
    nuviotClient = this;
    m_sysConfig = sysConfig;
    m_wifiConnectionHelper = wifiConnectionHelper;
    m_nuviotMqtt = wifiMqtt;
    m_cellMqtt = cellMqtt;

    m_nuviotMqtt->setMessageReceivedCallback(messagePublished_CallBack);
    m_cellMqtt->setMessageReceivedCallback(messagePublished_CallBack);
}
#endif

#ifdef CELLULAR_ENABLED
NuvIoTClient::NuvIoTClient(SIMModem *modem, WiFiConnectionHelper *wifiConnectionHelper, MQTT *cellMqtt, NuvIoTMQTT *wifiMqtt, Console *console, LedManager *ledManager, NuvIoTState *state, SysConfig *sysConfig, OtaServices *ota, Hal *hal)
{
    m_modem = modem;
    m_ledManager = ledManager;
    m_hal = hal;
    m_console = console;
    m_state = state;
    m_ota = ota;
    nuviotClient = this;
    m_sysConfig = sysConfig;
    m_wifiConnectionHelper = wifiConnectionHelper;
    m_nuviotMqtt = wifiMqtt;
    m_cellMqtt = cellMqtt;

    m_nuviotMqtt->setMessageReceivedCallback(messagePublished_CallBack);
    m_cellMqtt->setMessageReceivedCallback(messagePublished_CallBack);
}
#else
NuvIoTClient::NuvIoTClient( WiFiConnectionHelper *wifiConnectionHelper, NuvIoTMQTT *wifiMqtt, Console *console, LedManager *ledManager, NuvIoTState *state, SysConfig *sysConfig, OtaServices *ota, Hal *hal)
{
    m_ledManager = ledManager;
    m_hal = hal;
    m_console = console;
    m_state = state;
    m_ota = ota;
    nuviotClient = this;
    m_sysConfig = sysConfig;
    m_wifiConnectionHelper = wifiConnectionHelper;
    m_nuviotMqtt = wifiMqtt;
    m_nuviotMqtt->setMessageReceivedCallback(messagePublished_CallBack);
}
#endif

void NuvIoTClient::sendStatusUpdate(String currentState, String nextAction, String title, int afterDelay)
{
#ifdef LCD_DISPLAY
    m_display->drawStr(title.c_str(), currentState.c_str());
    delay(1000);
    m_display->drawStr(title.c_str(), nextAction.c_str());
#endif

    if (afterDelay > 0)
    {
        delay(afterDelay);
    }
}

#ifdef CELLULAR_ENABLED
void NuvIoTClient::enableGPS(bool enabled)
{
    m_gpsEnabled = enabled;
}
#endif



void NuvIoTClient::sendStatusUpdate(String currentState, String nextAction)
{
    sendStatusUpdate(currentState, nextAction, "Commo starting", 0);
}

void NuvIoTClient::handleError(String errorCode, String message)
{
#ifdef LCD_DISPLAY
    m_display->drawStr("ERROR", errorCode.c_str(), message.c_str());
#endif
    m_console->printError("err=" + errorCode + "," + message + ",abort");
    m_ledManager->setErrFlashRate(2);
    m_lastError = errorCode;

    delayAndCheckState(5000);
}

void NuvIoTClient::handleWarning(String errorCode, String message, int retryCount)
{
#ifdef LCD_DISPLAY
    m_display->drawStr("WARNING", errorCode.c_str(), message.c_str(), ("Retry Count " + String(retryCount)).c_str());
#endif
    m_console->printWarning("warning=" + errorCode + "," + message + ",retrycount=" + String(retryCount));
    m_ledManager->setErrFlashRate(8);
    m_lastWarning = errorCode;
    delayAndCheckState(1000);
}

void NuvIoTClient::delayAndCheckState(long ms)
{
    while (ms-- > 0)
    {
        m_state->loop();
        delay(1);
    }
}

bool NuvIoTClient::WifiConnect(bool isReconnect)
{
    m_wifiConnectionHelper->connect(isReconnect);
    if(m_wifiConnectionHelper->isConnected())
        m_nuviotMqtt->connect();

    return true;
}

#ifdef CELLULAR_ENABLED
bool NuvIoTClient::disconnectFromAPN()
{
    return m_modem->disconnectGPRS();
}

bool NuvIoTClient::connectToAPN(bool transparentMode, bool shouldConnectToAPN, unsigned long baudRate)
{
    sendStatusUpdate("Ready", "Connecting to Modem");
    delay(1000);

    m_modem->isModemOnline();

    m_console->println("connect=starting; // modem baud rate " + String(baudRate));

    int retryCount = 0;
    while (!m_modem->isModemOnline() && retryCount < 10)
    {
        handleWarning("MODEM001", "Fail - Find modem.", retryCount++);
        m_state->loop();
    }

    if (retryCount == 10)
    {
        handleError("MODEM001", "Fail - Find modem");
        m_hal->restart();
    }

    retryCount = 0;
    m_ledManager->setErrFlashRate(0);
#ifdef LCD_DISPLAY
    m_display->drawStr("Modem Online", "Resetting Modem");
#endif
    m_console->println("modem=online;");
    m_modem->setBaudRate(baudRate);
    m_modem->enableErrorMessages();
    sendStatusUpdate("Ready", "Resetting Modem");

    while (!m_modem->resetModem() && retryCount < 10)
    {
        handleWarning("MODEM002", "Fail - reset modem", retryCount++);
        m_state->loop();
    }

    if (retryCount == 10)
    {
        handleError("MODEM002", "Fail - reset modem");
        m_hal->restart();
    }

    retryCount = 0;
    m_ledManager->setErrFlashRate(0);
    m_console->println("modem=reset;");
#ifdef LCD_DISPLAY
    m_display->drawStr("Modem Reset", "Getting SIMID");
#endif

    String simId = m_modem->getSIMId();
    if (simId == "")
    {
        handleError("COMM0004", "Could not find SIM.");
        while (1)
            ;
    }

    retryCount = 0;
#ifdef LCD_DISPLAY
    m_display->drawStr("COMMS", "SIMID", simId.c_str());
#endif
    m_console->println("sim=" + simId + ";");
    delayAndCheckState(1000);
#ifdef LCD_DISPLAY
    m_display->drawStr("Got SIMID", "Initialize Modem");
#endif
    m_ledManager->setErrFlashRate(0);

    while (!m_modem->init() && retryCount < 10)
    {
        handleWarning("COMMS005", "Fail - init modem.", retryCount++);
    }

    if (retryCount == 10)
    {
        handleError("COMMS005", "Fail - init modem.");
        return false;
    }

    retryCount = 0;
    m_console->println("modem=initialized;");
#ifdef LCD_DISPLAY
    m_display->drawStr("COMM5", "Initialize Modem");
#endif
    delayAndCheckState(1000);
    m_ledManager->setErrFlashRate(0);

    if (this->m_gpsEnabled)
    {

        while (!m_modem->initGPS() && retryCount < 10)
        {
            handleWarning("COMMS006", "Fail - init GPS.", retryCount++);
        }

        if (retryCount == 10)
        {
            handleError("COMMS006", "Fail - init GPS");
            return false;
        }

        retryCount = 0;
        m_console->println("gps=online;");
#ifdef LCD_DISPLAY
        m_display->drawStr("COMM6", "GPS Read");
#endif
        delayAndCheckState(1000);
        m_ledManager->setErrFlashRate(0);
    }

    if (transparentMode)
    {
        sendStatusUpdate("Modem Reset", "Enabled transpent mode");

        retryCount = 0;

        while (!m_modem->enableTransparentMode() && retryCount < 10)
        {
            handleWarning("COMMS007", "Fail - set transparent mode.", retryCount++);
        }

        if (retryCount == 10)
        {
            handleError("COMMS007", "Fail - set transparent mode.");
            return false;
        }

        retryCount = 0;
        m_console->println("transparentmode=enabled;");
#ifdef LCD_DISPLAY
        m_display->drawStr("COMM7", "Set transparent mode.");
#endif
        delayAndCheckState(1000);
        m_ledManager->setErrFlashRate(0);

        sendStatusUpdate("Enabled transparent mode", "Connecting to APN");
    }
    else
    {
        sendStatusUpdate("Modem Reset", "Disabling Transprent Mode");
        while (!m_modem->disableTransparentMode() && retryCount < 10)
        {
            handleWarning("COMMS007", "Fail - disable transparent mode.", retryCount++);
        }

        if (retryCount == 10)
        {
            handleError("COMMS007", "Fail - disable transparent mode.");
            return false;
        }

        retryCount = 0;
        m_console->println("transparentmode=disabled;");

#ifdef LCD_DISPLAY
        m_display->drawStr("COMM7", "Disabled transparent mode.");
#endif
        delayAndCheckState(1000);
        m_ledManager->setErrFlashRate(0);

        sendStatusUpdate("Disabled transparent mode", "Connecting to APN");
    }

    if (shouldConnectToAPN)
    {
        retryCount = 0;

        while (!m_modem->connect("hologram", "", "") && retryCount < 10)
        {
            handleWarning("COMMS0008", "Failed to connect to APN", retryCount++);
            delayAndCheckState(1000);
        }

        if (retryCount == 10)
        {
            handleError("COMMS008", "Failed to connect to APN");
            return false;
        }

        retryCount = 0;
        m_console->println("apn=connected;");
#ifdef LCD_DISPLAY
        m_display->drawStr("COMM008", "Connected to APN");
#endif
        delayAndCheckState(1000);
        m_ledManager->setErrFlashRate(0);
    }

    return true;
}

#define RETRY_COUNT 5

bool NuvIoTClient::CellularConnect(bool isReconnect, unsigned long baudRate)
{
    bool transparentMode = false;

    isReconnect = false;

    if (!m_modem->isServiceConnected() || !isReconnect)
    {
        m_state->setIsCellConnected(false);
        m_state->setCellIPAddress("not connected");
        m_console->println("serviceconnected=false; // will connect to GRPS with baud rate " + String(baudRate));
        if (!connectToAPN(transparentMode, true, baudRate))
        {
            return false;
        }
        else 
        {
            m_state->setCellIPAddress(m_modem->getIPAddress());
        }

    }
    else
    {
        m_console->println("serviceconnected=true; // continue to connect to MQTT");
    }

    int retryCount = 0;

    m_state->loop();
    if (m_sysConfig->SrvrType == "mqtt")
    {
        retryCount = 0;
        sendStatusUpdate("Connected to APN", "Connecting to MQTT");
        while (!m_modem->connectServer(m_sysConfig->SrvrHostName, "1883") && retryCount < RETRY_COUNT)
        {
            handleWarning("MQTT001", "Failed to connect to mqtt server: " + m_sysConfig->SrvrHostName, retryCount++);
            delayAndCheckState(1000);
        }

        if (retryCount == RETRY_COUNT)
        {
            handleError("MQTT001", "Failed to connect to mqtt server: " + m_sysConfig->SrvrHostName);
            return false;
        }

        retryCount = 0;
        m_console->println("mqttserver=connected;");
        sendStatusUpdate("MQTT", "MQTT Connected");
        delayAndCheckState(1000);
        m_ledManager->setErrFlashRate(0);

        m_console->println("Will connect to [" + m_sysConfig->SrvrUID + "] [" + m_sysConfig->SrvrPWD + "] [" + m_sysConfig->DeviceId + "]");

        if (!m_cellMqtt->connect(m_sysConfig->SrvrUID, m_sysConfig->SrvrPWD, m_sysConfig->DeviceId))
        {
            handleError("MQTT002", "Failed to authenticate to m_mqtt: " + m_sysConfig->SrvrHostName);
            return false;
        }

        m_state->setIsCellConnected(true);

        retryCount = 0;
        m_console->println("mqtt=authorized;");
        sendStatusUpdate("MQTT Authorized", "Publish Connect");
        delayAndCheckState(1000);
        m_ledManager->setErrFlashRate(0);

        String onlinePayload = "rssi=" + String(m_modem->getSignalQuality()) + ",reconnect=" + (isReconnect ? "true" : "false") + ",";
        onlinePayload += "ipAddress=" + String(m_modem->getIPAddress()) + ",";
        onlinePayload += "sim=" + m_modem->getSIMId() + ",";
        onlinePayload += m_state->getRemoteProperties();

        while (!m_cellMqtt->publish("nuviot/srvr/dvcsrvc/" + m_sysConfig->DeviceId + "/online", onlinePayload, QOS0) && retryCount < RETRY_COUNT)
        {
            handleWarning("MQTT003", "Failed publish nuviot/dvconline.", retryCount++);
            delayAndCheckState(1000);
        }

        if (retryCount == RETRY_COUNT)
        {
            handleError("MQTT003", "Failed publish [nuviot/dvconline].");
            return false;
        }

        retryCount = 0;
        m_console->println("mqtt=publishonline;");
        sendStatusUpdate("Published Connect", "Subscribe to sys msgs");
        delayAndCheckState(1000);
        m_ledManager->setErrFlashRate(0);

        while (m_cellMqtt->subscribe("nuviot/dvcsrvc/" + m_sysConfig->DeviceId + "/#", QOS1) == -1 && retryCount < RETRY_COUNT)
        {
            handleWarning("MQTT004", "Failed subscribe to [nuviot/dvcsrvc].", retryCount++);
            delayAndCheckState(1000);
        }

        if (retryCount == RETRY_COUNT)
        {
            handleError("MQTT004", "Failed subscribe to [nuviot/dvcsrvc].");
            return false;
        }

        retryCount = 0;
        m_console->println("mqtt=subscribed;");
        sendStatusUpdate("Subscribed to sys msgs", "Ready");
        delayAndCheckState(1000);
        m_ledManager->setErrFlashRate(0);
    }
    else
    {
        m_modem->setBearer();
    }

    return true;
}
#endif

void NuvIoTClient::messagePublished(String topic, unsigned char *payload, size_t length)
{
    String originalTopic = topic;

    String parts[10];
    int partIdx = 0;
    int start = 0;
    int topicLen = topic.length();
    for (int idx = 0; idx < topicLen; ++idx)
    {
        switch (topic[idx])
        {
        case '/':
            if (partIdx >= 9) return;
            topic[idx] = 0x00;
            String segment = String(&topic[start]);
            parts[partIdx++] = segment;

            start = idx + 1;
            break;
        }
    }

    // Stick the final part where it belongs.
    String finalSegement = String(&topic[start]);
    parts[partIdx++] = finalSegement;

    if (partIdx >= 4 && parts[0] == "nuviot" && parts[1] == "dvcsrvc" && parts[3] == "update")
    {
        String url;
        if (partIdx != 5 || parts[2] != m_sysConfig->DeviceId)
        {
            m_console->printError(F("[OTA] rejected firmware update command"));
            return;
        }

        if (m_wifiConnectionHelper->isConnected())
        {
            if (OtaServices::buildDownloadUrl(parts[4], payload, length, url))
                m_ota->downloadOverWiFi(url);
            else
                m_console->printError(F("[OTA] rejected firmware update command"));
            return;
        }

#ifdef CELLULAR_ENABLED
        // The old request-ID-only cellular protocol remains explicitly isolated.
        // Do not translate a new HTTPS request into a legacy HTTP download.
        if (length == 0 && m_sysConfig->CellEnabled &&
            OtaServices::buildLegacyDownloadUrl(parts[4], url))
            m_ota->start(url);
        else
            m_console->printError(F("[OTA] cellular HTTPS update not qualified"));
#else
        m_console->printError(F("[OTA] Wi-Fi unavailable for secure update"));
#endif
        return;
    }

    m_console->println("mqttrecv=" + originalTopic + "; // length=" + String(length));
    if (m_messageReceivedCallback != NULL)
        m_messageReceivedCallback(originalTopic, payload, length);

    for (int idx = 0; idx < partIdx; ++idx)
    {
        m_console->printVerbose(String(idx) + ". " + parts[idx]);
    }

    if (partIdx >= 4)
    {
        if (parts[0] == "nuviot" &&
            parts[1] == "dvcsrvc")
        {
            /* ok if we were on a small micro-controller, I'd probably be less tempted 
             * to take a short cut and use a string...we'll we aren't.
             */
            String action = parts[3];
            String fieldType = "";
            String field = "";
            String value = "";

            if (action == "setproperty")
            {
                if (partIdx >= 5)
                {
                    int propertyState = 0;
                    for (int i = 0; i < length; i++)
                    {
                        if (((char)payload[i]) == ',')
                        {
                            propertyState = 1;
                        }
                        else if (((char)payload[i]) == '=')
                        {
                            propertyState = 2;
                        }
                        else
                        {
                            if (propertyState == 0)
                            {
                                fieldType += (char)payload[i];
                            }
                            else if (propertyState == 1)
                            {
                                field += (char)payload[i];
                            }
                            else if (propertyState == 2)
                            {
                                value += (char)payload[i];
                            }
                        }
                    }

                    m_state->updateProperty(fieldType, field, value);
                }
            }
            else if (action == "ioconfig" && partIdx > 4)
            {
                value = parts[4];

                if (value == "query")
                {
                    String payload = m_state->getIOConfigSettings();
                    String topic = "nuviot/srvr/dvcsrvc/" + m_sysConfig->DeviceId + "/ioconfig";
                    if (m_nuviotMqtt != NULL)
                    {
                        m_nuviotMqtt->publish(topic, payload);
                    }
#ifdef CELLULAR_ENABLED                    
                    else if (m_cellMqtt != NULL)
                    {
                        m_cellMqtt->publish(topic, payload, QOS0);
                    }
#endif                    
                }
                else
                {
                    String settings[16];
                    int charPointer = 0;
                    for (int idx = 0; idx < 8; ++idx)
                    {
                        String config = "";
                        while (payload[charPointer] != ',')
                            config += (char)payload[charPointer++];

                        charPointer++;

                        /* yes there is a better, please please implement
                           KDW 2023/9/16 */
                        String zero = "";
                        String scaler = "";
                        String calibration = "";

                        while (payload[charPointer] != ',')
                            zero += (char)payload[charPointer++];

                        charPointer++;
                        
                        while (payload[charPointer] != ',')
                            scaler += (char)payload[charPointer++];

                        charPointer++;
                        
                        while (payload[charPointer] != ',')
                            calibration += (char)payload[charPointer++];

                        charPointer++;

                        int32_t configValue = atoi(config.c_str());
                        float zeroValue = atof(zero.c_str());
                        float scalerValue = atof(scaler.c_str());
                        float calibrationValue = atof(calibration.c_str());

                        if (value == "adc")
                            m_state->setADCConfig(idx, configValue, zeroValue, scalerValue, calibrationValue);
                        else if (value == "gpio")
                            m_state->setIOCConfig(idx, configValue, zeroValue, scalerValue, calibrationValue);
                    }

                    m_state->persistConfig();
                }
            }            
            else if (action == "properties")
            {
                if (parts[4] == "query")
                {
                    String payload = m_state->getRemoteProperties();
                    String topic = "nuviot/srvr/dvcsrvc/" + m_sysConfig->DeviceId + "/state";
                    m_console->println("[State__SendProperties] topic=" + topic + ";");
                    m_console->println("[State__SendProperties] payload=" + payload + ";");

                    #ifdef CELLULAR_ENABLED
                    if(m_sysConfig->CellEnabled) {
                        m_cellMqtt->publish(topic, payload, QOS0);
                    }
                    #endif

                    if(m_sysConfig->WiFiEnabled) {
                        m_nuviotMqtt->publish(topic, payload);
                    }
                }
            }
            else if (action == "ioconfig")
            {
            }
            else if (action == "restart")
            {
                m_hal->restart();
            }
              else if(action == "command") {
                    if(partIdx >= 5) {
                        String command = parts[4];                                    
                        m_commandHandler(command, payload, length);
                    }
                }
        }
    }
}