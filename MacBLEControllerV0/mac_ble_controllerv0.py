import asyncio
from bleak import BleakClient, BleakScanner, BleakError

# UUIDs (same as ESP32)
UUID_SERVICE_RC_CAR = "12345678-1234-5678-1234-56789abcdef0"
UUID_CHARACTERISTIC_CONTROL = "12345678-1234-5678-1234-56789abcdef1"
UUID_CHARACTERISTIC_TELEMETRY = "12345678-1234-5678-1234-56789abcdef2"

# Function to receive telemetry updates
def notification_handler(sender, data):
    print(f"Telemetry Update: {data.decode()}")

async def run_ble_client():
    try:
        # Scan for the ESP32 RC Car
        print("Scanning for ESP32_RC_CAR...")
        device = None
        try:
            devices = await BleakScanner.discover()
            for d in devices:
                # Check if device has a name before comparing
                if d.name and "ESP32_RC_CAR" in d.name:
                    device = d
                    break
        except BleakError as e:
            print(f"Bluetooth Error: {e}")
            print("Please make sure Bluetooth is turned on and try again.")
            return
        
        if not device:
            print("ESP32 RC Car not found. Make sure the device is powered on and in range.")
            return

        print(f"Connecting to {device.name} ({device.address})...")

        try:
            async with BleakClient(device.address) as client:
                print("Connected!")

                # Debug: Print all services and characteristics
                services = await client.get_services()
                print("\nAvailable Services:")
                for service in services:
                    print(f"Service: {service.uuid}")
                    for char in service.characteristics:
                        print(f"  Characteristic: {char.uuid}")
                        print(f"  Properties: {char.properties}")
                print()  # Empty line for readability

                try:
                    # Enable telemetry notifications if available
                    await client.start_notify(UUID_CHARACTERISTIC_TELEMETRY, notification_handler)
                    print("Telemetry notifications enabled")
                except BleakError as e:
                    print(f"Warning: Could not enable telemetry (this is optional): {e}")
                    print("Continuing without telemetry...")

                while True:
                    command = input("Enter command (F=Forward, B=Backward, L=Left, R=Right, Q=Quit): ").strip().upper()
                    if command == "Q":
                        break
                    elif command in ["F", "B", "L", "R"]:
                        try:
                            await client.write_gatt_char(UUID_CHARACTERISTIC_CONTROL, command.encode(), response=True)
                            print(f"Sent Command: {command}")
                        except BleakError as e:
                            print(f"Error sending command: {e}")
                    else:
                        print("Invalid Command!")

                try:
                    # Only try to stop notifications if we successfully started them
                    await client.stop_notify(UUID_CHARACTERISTIC_TELEMETRY)
                except:
                    pass  # Ignore errors when stopping notifications

        except BleakError as e:
            print(f"Connection error: {e}")
            
    except Exception as e:
        print(f"An unexpected error occurred: {e}")

# Run the BLE client
try:
    asyncio.run(run_ble_client())
except KeyboardInterrupt:
    print("\nProgram terminated by user")
