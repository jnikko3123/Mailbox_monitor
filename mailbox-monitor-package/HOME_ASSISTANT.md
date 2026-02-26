# Home Assistant Integration Guide

Complete guide to integrate your ESP32-P4 Mailbox Monitor with Home Assistant.

## Quick Setup

### 1. Add REST Sensor

Add to your `configuration.yaml`:

```yaml
sensor:
  - platform: rest
    name: "Mailbox Status"
    resource: "http://192.168.1.100/status"  # Change to your ESP32 IP
    scan_interval: 10
    json_attributes:
      - door_open
      - mail_detected
      - mail_count
      - led_enabled
      - ip_address
    value_template: "{{ value_json.mail_count }}"
    unit_of_measurement: "items"
```

### 2. Create Binary Sensors

Add template binary sensors:

```yaml
binary_sensor:
  - platform: template
    sensors:
      mailbox_door:
        friendly_name: "Mailbox Door"
        device_class: door
        value_template: "{{ state_attr('sensor.mailbox_status', 'door_open') }}"
      
      mailbox_has_mail:
        friendly_name: "Mailbox Has Mail"
        device_class: occupancy
        value_template: "{{ state_attr('sensor.mailbox_status', 'mail_detected') }}"
```

### 3. Add Webhook Automation

Add to `configuration.yaml` or `automations.yaml`:

```yaml
automation:
  - alias: "Mailbox - Mail Detected"
    trigger:
      - platform: webhook
        webhook_id: mailbox_event
    condition:
      - condition: template
        value_template: "{{ trigger.json.event == 'mail_detected' }}"
    action:
      - service: notify.mobile_app_your_phone
        data:
          title: "📬 Mail Delivery"
          message: "You've got mail!"
          data:
            notification_icon: "mdi:mailbox"
            tag: "mailbox"
            
  - alias: "Mailbox - Door Opened"
    trigger:
      - platform: webhook
        webhook_id: mailbox_event
    condition:
      - condition: template
        value_template: "{{ trigger.json.event == 'door_opened' }}"
    action:
      - service: notify.mobile_app_your_phone
        data:
          title: "📭 Mailbox Accessed"
          message: "Mailbox door was opened"
          data:
            tag: "mailbox"
```

### 4. Restart Home Assistant

```bash
# In HA UI: Settings → System → Restart
```

## Dashboard Card

### Mushroom Cards Example

```yaml
type: vertical-stack
cards:
  - type: custom:mushroom-entity-card
    entity: binary_sensor.mailbox_has_mail
    name: Mail Detected
    icon: mdi:mailbox
    icon_color: >-
      {{ 'green' if is_state('binary_sensor.mailbox_has_mail', 'on') else
      'grey' }}
    
  - type: custom:mushroom-entity-card
    entity: binary_sensor.mailbox_door
    name: Door Status
    icon: mdi:door
    icon_color: >-
      {{ 'orange' if is_state('binary_sensor.mailbox_door', 'on') else 'blue'
      }}
    
  - type: custom:mushroom-entity-card
    entity: sensor.mailbox_status
    name: Mail Count
    icon: mdi:email-multiple
```

### Standard Entities Card

```yaml
type: entities
title: Mailbox Monitor
entities:
  - entity: binary_sensor.mailbox_has_mail
    name: Has Mail
  - entity: binary_sensor.mailbox_door
    name: Door
  - entity: sensor.mailbox_status
    name: Mail Count
  - type: button
    name: Reset Counter
    tap_action:
      action: call-service
      service: rest_command.reset_mailbox
```

## Advanced Features

### REST Commands

Add control commands in `configuration.yaml`:

```yaml
rest_command:
  reset_mailbox:
    url: "http://192.168.1.100/reset"
    method: POST
    
  mailbox_led_on:
    url: "http://192.168.1.100/led"
    method: POST
    payload: "on"
    
  mailbox_led_off:
    url: "http://192.168.1.100/led"
    method: POST
    payload: "off"
```

### Switch for LED Control

```yaml
switch:
  - platform: template
    switches:
      mailbox_led:
        friendly_name: "Mailbox LED"
        value_template: "{{ state_attr('sensor.mailbox_status', 'led_enabled') }}"
        turn_on:
          service: rest_command.mailbox_led_on
        turn_off:
          service: rest_command.mailbox_led_off
        icon_template: mdi:led-strip
```

### Input Helper for Mail Counter

```yaml
input_number:
  mailbox_counter:
    name: Mailbox Delivery Counter
    min: 0
    max: 100
    step: 1
    mode: box
    icon: mdi:email-multiple
```

### Counter Tracking Automation

```yaml
automation:
  - alias: "Mailbox - Update Counter"
    trigger:
      - platform: state
        entity_id: sensor.mailbox_status
        attribute: mail_count
    action:
      - service: input_number.set_value
        target:
          entity_id: input_number.mailbox_counter
        data:
          value: "{{ state_attr('sensor.mailbox_status', 'mail_count') }}"
```

### Daily Reset

```yaml
automation:
  - alias: "Mailbox - Daily Reset"
    trigger:
      - platform: time
        at: "00:00:00"
    action:
      - service: rest_command.reset_mailbox
```

## Notifications

### Mobile App Notification

```yaml
automation:
  - alias: "Mailbox - Mail Delivery Alert"
    trigger:
      - platform: webhook
        webhook_id: mailbox_event
    condition:
      - condition: template
        value_template: "{{ trigger.json.event == 'mail_detected' }}"
    action:
      - service: notify.mobile_app_your_phone
        data:
          title: "📬 Mail Delivery"
          message: >
            You received mail! 
            Total deliveries today: {{ state_attr('sensor.mailbox_status', 'mail_count') }}
          data:
            notification_icon: "mdi:mailbox"
            tag: "mailbox"
            color: "#4CAF50"
            actions:
              - action: "RESET_MAILBOX"
                title: "Mark as Retrieved"
```

### Action Handler

```yaml
automation:
  - alias: "Mailbox - Handle Notification Action"
    trigger:
      - platform: event
        event_type: mobile_app_notification_action
        event_data:
          action: "RESET_MAILBOX"
    action:
      - service: rest_command.reset_mailbox
```

### TTS Announcement

```yaml
automation:
  - alias: "Mailbox - Voice Alert"
    trigger:
      - platform: webhook
        webhook_id: mailbox_event
    condition:
      - condition: template
        value_template: "{{ trigger.json.event == 'mail_detected' }}"
      - condition: state
        entity_id: binary_sensor.someone_home
        state: "on"
    action:
      - service: tts.google_translate_say
        target:
          entity_id: media_player.living_room_speaker
        data:
          message: "You have received mail in the mailbox"
```

## Lovelace Dashboard Examples

### Full Dashboard

```yaml
type: vertical-stack
title: Mailbox Monitor
cards:
  # Status Overview
  - type: horizontal-stack
    cards:
      - type: custom:mushroom-entity-card
        entity: binary_sensor.mailbox_has_mail
        name: Mail
        icon: mdi:mailbox
        tap_action:
          action: more-info
        
      - type: custom:mushroom-entity-card
        entity: binary_sensor.mailbox_door
        name: Door
        icon: mdi:door
        
  # Mail Count
  - type: custom:mushroom-entity-card
    entity: sensor.mailbox_status
    name: Deliveries Today
    icon: mdi:email-multiple
    
  # Controls
  - type: horizontal-stack
    cards:
      - type: button
        name: Reset Count
        icon: mdi:restart
        tap_action:
          action: call-service
          service: rest_command.reset_mailbox
          
      - type: button
        entity: switch.mailbox_led
        name: LED Control
        show_state: true
```

### History Graph

```yaml
type: history-graph
title: Mailbox Activity
hours_to_show: 24
entities:
  - entity: binary_sensor.mailbox_has_mail
    name: Mail Detected
  - entity: binary_sensor.mailbox_door
    name: Door Status
  - entity: sensor.mailbox_status
    name: Mail Count
```

## Statistics & Analytics

### Create Long-term Statistics

```yaml
sensor:
  - platform: history_stats
    name: "Mailbox Openings Today"
    entity_id: binary_sensor.mailbox_door
    state: "on"
    type: count
    start: "{{ now().replace(hour=0, minute=0, second=0) }}"
    end: "{{ now() }}"
    
  - platform: history_stats
    name: "Mailbox Open Duration Today"
    entity_id: binary_sensor.mailbox_door
    state: "on"
    type: time
    start: "{{ now().replace(hour=0, minute=0, second=0) }}"
    end: "{{ now() }}"
```

### Weekly Summary

```yaml
automation:
  - alias: "Mailbox - Weekly Report"
    trigger:
      - platform: time
        at: "18:00:00"
    condition:
      - condition: time
        weekday:
          - sun
    action:
      - service: notify.mobile_app_your_phone
        data:
          title: "📊 Weekly Mailbox Summary"
          message: >
            This week you received {{ states('input_number.mailbox_counter') }} mail deliveries.
            Mailbox was opened {{ states('sensor.mailbox_openings_today') }} times.
```

## Troubleshooting

### Sensor Not Updating

Check:
1. ESP32 is powered and on network
2. IP address is correct in `configuration.yaml`
3. `http://YOUR_ESP_IP/status` returns JSON
4. Check HA logs for errors

### Webhooks Not Working

1. Verify ESP32 has correct webhook URL
2. Check HA logs: Settings → System → Logs
3. Test webhook manually:
   ```bash
   curl -X POST http://YOUR_HA_IP:8123/api/webhook/mailbox_event \
     -H "Content-Type: application/json" \
     -d '{"event": "mail_detected"}'
   ```

### Mobile Notifications Not Appearing

1. Check mobile app is installed and configured
2. Verify notification entity name matches your phone
3. Check notification permissions on mobile device

## MQTT Alternative (Future)

For better integration, consider adding MQTT:

```yaml
mqtt:
  sensor:
    - name: "Mailbox Status"
      state_topic: "mailbox/status"
      json_attributes_topic: "mailbox/attributes"
      
  binary_sensor:
    - name: "Mailbox Door"
      state_topic: "mailbox/door"
      payload_on: "open"
      payload_off: "closed"
      device_class: door
```

This requires modifying ESP32 firmware to publish MQTT messages.

## Best Practices

1. **Use Static IP** for ESP32 (configure in router DHCP)
2. **Backup configurations** before major changes
3. **Test automations** with manual triggers
4. **Monitor battery** if using battery backup
5. **Update firmware** when new features added

## Complete Example Configuration

See `home_assistant_example.yaml` in this repository for a complete, copy-paste ready configuration.
