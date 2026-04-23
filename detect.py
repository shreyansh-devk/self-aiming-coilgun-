from ultralytics import YOLO
import cv2
import serial
import time

# --- 1. SETUP ARDUINO CONNECTION ---
# Change 'COM3' to whatever port your Arduino is on (e.g., '/dev/ttyUSB0' for Linux/Mac)
try:
    arduino = serial.Serial('COM3', 115200, timeout=0.1)
    time.sleep(2) # Give Arduino time to reset after opening serial
    print("Arduino connected successfully!")
except:
    print("WARNING: Arduino not found. Running in Vision-Only mode.")
    arduino = None

# load trained model
model = YOLO("best.pt")

# open camera 
cap = cv2.VideoCapture(1)

# Get frame dimensions
FRAME_W = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
FRAME_H = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
CENTER_X = FRAME_W // 2
CENTER_Y = FRAME_H // 2

# Hardware & Tuning Constants
CONF_THRESHOLD = 0.95
FOV_H = 60  # Adjust based on your webcam's horizontal field of view
FOV_V = 45  # Adjust based on your webcam's vertical field of view
KILLZONE_RADIUS = 30 # Pixels from center that count as a "locked on" target

while True:
    ret, frame = cap.read()
    if not ret:
        break

    results = model(frame)
    display_frame = frame.copy()

    # Draw the static "Crosshair" in the center of the screen
    cv2.circle(display_frame, (CENTER_X, CENTER_Y), KILLZONE_RADIUS, (0, 0, 255), 1)
    cv2.line(display_frame, (CENTER_X - 40, CENTER_Y), (CENTER_X + 40, CENTER_Y), (0, 0, 255), 1)
    cv2.line(display_frame, (CENTER_X, CENTER_Y - 40), (CENTER_X, CENTER_Y + 40), (0, 0, 255), 1)

    for box in results.boxes:
        conf = float(box.conf)

        if conf > CONF_THRESHOLD:
            # bounding box coordinates
            x1, y1, x2, y2 = map(int, box.xyxy)

            # center of the balloon
            cx = int((x1 + x2) / 2)
            cy = int((y1 + y2) / 2)

            # --- 2. THE MATH (PIXELS TO ANGLES) ---
            # Calculate how far off-center the target is (-1.0 to 1.0)
            offset_x = (cx - CENTER_X) / CENTER_X
            offset_y = (cy - CENTER_Y) / CENTER_Y

            # Convert to Servo Angles (90 is dead center)
            pan_angle = int(90 - (offset_x * (FOV_H / 2))) 
            tilt_angle = int(90 + (offset_y * (FOV_V / 2))) 
            
            # Clamp angles between 0 and 180 to protect servos
            pan_angle = max(0, min(180, pan_angle))
            tilt_angle = max(0, min(180, tilt_angle))

            # --- 3. THE FIRE LOGIC ---
            # Check if the balloon center is inside the red Crosshair
            distance_from_center = ((cx - CENTER_X)**2 + (cy - CENTER_Y)**2)**0.5
            fire_cmd = 1 if distance_from_center <= KILLZONE_RADIUS else 0

            # Send command to Arduino ("P90 T90 F1\n")
            if arduino:
                command = f"P{pan_angle} T{tilt_angle} F{fire_cmd}\n"
                arduino.write(command.encode('utf-8'))
                
                # Debug print to terminal
                action = "FIRE!" if fire_cmd else "Tracking..."
                print(f"Target: ({cx},{cy}) | Sending: {command.strip()} | {action}")

            # --- VISUALS ---
            box_color = (0, 0, 255) if fire_cmd else (0, 255, 0) # Box turns red when locked on
            cv2.rectangle(display_frame, (x1,y1), (x2,y2), box_color, 2)
            cv2.circle(display_frame, (cx, cy), 5, box_color, -1)
            cv2.putText(display_frame, f"P:{pan_angle} T:{tilt_angle}", (x1, y1 - 10), 
                        cv2.FONT_HERSHEY_SIMPLEX, 0.6, box_color, 2)

    cv2.imshow("Hunter-Killer Vision", display_frame)

    if cv2.waitKey(1) == 27:
        break

if arduino:
    arduino.close()
cap.release()
cv2.destroyAllWindows()