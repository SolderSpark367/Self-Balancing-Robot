// Self-balancing robot PROTOTYPE: ESP32-WROVER + MPU-6050 + L298N
// Needs ESP32 Arduino core 3.x. Not tested on hardware.
// Pins assume the camera is UNPLUGGED. Match them to your wiring.
#include <Wire.h>

const int SDA_PIN = 21, SCL_PIN = 22;
const int ENA = 25, IN1 = 26, IN2 = 27;   // left motor
const int ENB = 33, IN3 = 32, IN4 = 23;   // right motor

// Tune these
float Kp = 20, Ki = 0, Kd = 0.8;
float setpoint = 0;          // angle where the robot balances
const int MIN_PWM = 60;      // smallest value that turns the motors
const float FALL_ANGLE = 35; // stop if tilted past this

const int MPU = 0x68;
float angle = 0, integral = 0, gyroBias = 0;
unsigned long lastTime;

bool readMPU(float &accAngle, float &gyroRate) {
  Wire.beginTransmission(MPU);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU, 14) != 14) return false;
  int16_t v[7];
  for (int i = 0; i < 7; i++) {
    int hi = Wire.read();
    int lo = Wire.read();
    v[i] = (hi << 8) | lo;
  }
  // Assumes X points forward and Z up. Change if mounted differently.
  accAngle = atan2(-(float)v[0], (float)v[2]) * 180.0 / PI;
  gyroRate = v[5] / 131.0;
  return true;
}

void setMotor(int en, int a, int b, int speed) {
  int pwm = 0;
  if (speed != 0) pwm = constrain(abs(speed) + MIN_PWM, 0, 255);
  digitalWrite(a, speed > 0);
  digitalWrite(b, speed < 0);
  ledcWrite(en, pwm);
}

void drive(int speed) {
  setMotor(ENA, IN1, IN2, speed);
  setMotor(ENB, IN3, IN4, speed);
}

void setup() {
  Serial.begin(115200);
  for (int p : {IN1, IN2, IN3, IN4}) pinMode(p, OUTPUT);
  ledcAttach(ENA, 1000, 8);
  ledcAttach(ENB, 1000, 8);
  drive(0);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);
  Wire.beginTransmission(MPU);
  Wire.write(0x6B);  // wake up the sensor
  Wire.write(0);
  if (Wire.endTransmission() != 0) {
    Serial.println("MPU-6050 not found");
    while (true) delay(1000);
  }
  delay(100);

  Serial.println("Hold the robot still and upright...");
  float a, g, sum = 0;
  int count = 0;
  for (int i = 0; i < 500; i++) {
    if (readMPU(a, g)) { sum += g; count++; angle = a; }
    delay(4);
  }
  if (count) gyroBias = sum / count;
  lastTime = micros();
}

void loop() {
  if (micros() - lastTime < 5000) return;  // about 200 Hz
  float dt = (micros() - lastTime) / 1000000.0;
  lastTime = micros();

  float accAngle, rate;
  if (!readMPU(accAngle, rate)) { drive(0); return; }
  rate -= gyroBias;

  // Complementary filter: blend gyro and accelerometer
  angle = 0.98 * (angle + rate * dt) + 0.02 * accAngle;

  float error = angle - setpoint;
  if (abs(error) > FALL_ANGLE) { integral = 0; drive(0); return; }

  integral = constrain(integral + error * dt, -50, 50);
  float output = Kp * error + Ki * integral + Kd * rate;
  drive(constrain((int)output, -255, 255));

  static int n = 0;
  if (++n >= 40) { n = 0; Serial.println(angle); }
}
