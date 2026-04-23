#include <Servo.h>


// 1. HARDWARE PIN MAPPING

const int irSensorPin = 2;    
const int scr1Pin = 4;        
const int scr2Pin = 5;        
const int safetySwitch = 7;  
const int panServoPin = 9;   
const int tiltServoPin = 10; 

// 2. SYSTEM OBJECTS & STATE VARIABLES
Servo panServo;
Servo tiltServo;
volatile bool stage1Fired = false; 
unsigned long lastFireTime = 0;
const unsigned long cooldownTimer = 2000; // 2 seconds to recharge capacitors

// 3. INITIALIZATION

void setup() {
  // Start high-speed comms with Laptop/Python
  Serial.begin(115200); 
  
  // Configure Pins
  pinMode(scr1Pin, OUTPUT);
  pinMode(scr2Pin, OUTPUT);
  pinMode(safetySwitch, INPUT_PULLUP); // Active LOW
  pinMode(irSensorPin, INPUT);         // Assuming Active LOW IR module

  // STRICT SAFETY: Ensure SCRs boot in the OFF position
  digitalWrite(scr1Pin, LOW);
  digitalWrite(scr2Pin, LOW);

  // Attach and center servos
  panServo.attach(panServoPin);
  tiltServo.attach(tiltServoPin);
  panServo.write(90);
  tiltServo.write(90);

  // Arm the Hardware Interrupt for the IR Sensor
  // When Pin 2 goes from HIGH to LOW, freeze the main loop and run triggerStageTwo()
  attachInterrupt(digitalPinToInterrupt(irSensorPin), triggerStageTwo, FALLING);
}

// ==========================================
// 4. THE MAIN LISTENER LOOP
// ==========================================
void loop() {
  // Check if Python sent a new targeting packet
  if (Serial.available() > 0) {
    String data = Serial.readStringUntil('\n');
    parseAndExecuteCommand(data);
  }
}

// ==========================================
// 5. PARSING & MECHATRONICS
// ==========================================
void parseAndExecuteCommand(String command) {
  // Locate the command headers in the string (e.g., "P90 T45 F1")
  int pIndex = command.indexOf('P');
  int tIndex = command.indexOf('T');
  int fIndex = command.indexOf('F');

  if (pIndex != -1 && tIndex != -1 && fIndex != -1) {
    // Extract the raw integers
    int panAngle = command.substring(pIndex + 1, tIndex).toInt();
    int tiltAngle = command.substring(tIndex + 1, fIndex).toInt();
    int fireCmd = command.substring(fIndex + 1).toInt();

    // Move the servos (constrained to prevent mechanical damage)
    panServo.write(constrain(panAngle, 0, 180));
    tiltServo.write(constrain(tiltAngle, 0, 180));

    // CHECK THE KILL-CHAIN:
    // 1. Is Python requesting a fire?
    // 2. Is the physical safety button pressed?
    // 3. Have 2 seconds passed since the last shot?
    bool safetyIsOff = (digitalRead(safetySwitch) == LOW); 
    
    if (fireCmd == 1 && safetyIsOff && (millis() - lastFireTime > cooldownTimer)) {
      fireStageOne();
    }
  }
}

// ==========================================
// 6. PRIMARY IGNITION (STAGE 1)
// ==========================================
void fireStageOne() {
  // Lock the cooldown timer
  lastFireTime = millis();
  
  // Arm Stage 2
  stage1Fired = true; 

  // Send a 2ms pulse to Optocoupler 1 -> SCR 1 -> Capacitor 1
  digitalWrite(scr1Pin, HIGH);
  delay(2); 
  digitalWrite(scr1Pin, LOW);
  
  // The iron nail is now accelerating toward the IR sensor...
}

// ==========================================
// 7. SECONDARY IGNITION (STAGE 2 ISR)
// ==========================================
void triggerStageTwo() {
  // Only fire if Stage 1 just launched a projectile.
  // This stops Stage 2 from firing if you accidentally touch the IR sensor.
  if (stage1Fired) {
    
    // Send a pulse to Optocoupler 2 -> SCR 2 -> Capacitor 2
    digitalWrite(scr2Pin, HIGH); 
    
    // delay() crashes inside an interrupt. Use microsecond hardware delay.
    delayMicroseconds(1000); // 1ms pulse to latch the SCR gate
    
    digitalWrite(scr2Pin, LOW);
    
    // Disarm Stage 2 until the next Python target lock
    stage1Fired = false; 
  }
}