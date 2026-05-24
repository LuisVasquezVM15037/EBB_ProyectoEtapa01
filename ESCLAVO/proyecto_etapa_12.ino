//UNIVERSIDAD DE EL SALVADOR
//FACULTAD DE INGENIERIA Y ARQUITECTURA
//SISTEMAS EMBEBIDOS CICLO 01 - 2025
//PROYECTO ETAPA 1

//ESCLAVO

//Agregando Librerias necesarias
#include <Wire.h>
#include <stdint.h>

//Se crea la estructura SensorData que se enviará con
//Las lecturas hacia el MAESTRO

/* Al usar tipos de tamaño fijo, nos aseguramos de que el
paquete pese exactamente 4 bytes, evitando desbordamientos
o alineaciones incorrectas en el bus I2C. */
struct SensorData {
  int16_t temp; // 2 bytes: Temperatura en grados Celsius (permite valores negativos)
  uint8_t pirFlags; // 1 byte:  Mapa de bits para hasta 8 sensores de movimiento
  uint8_t puerta; // 1 byte:  Estado lógico de la puerta principal (1 = Cerrada, 0 = Abierta)
};

// Instancia global de la estructura
SensorData sensors; 

// Definición de pines en constantes globales
const int pir1 = 2; // PIR Sala
const int pir2 = 3; // PIR Cocina
const int pir3 = 4; // PIR Patio
const int sw = 5; 	// Sensor magnético de puerta
const int tempPin = A0; // Sensor Temperatura TMP36
//*************************************************************************************
void setup() {
  // Inicialización del bus I2C asignando la dirección 8 a este dispositivo esclavo
  Wire.begin(8);
  // Se vincula la interrupción de hardware del bus I2C a la función 'enviar'.
  // Esta función se ejecutará automáticamente y en segundo plano cuando el Master lo solicite.
  Wire.onRequest(enviar);
	
  // Configuración de pines digitales
  pinMode(pir1, INPUT);
  pinMode(pir2, INPUT);
  pinMode(pir3, INPUT);
  pinMode(sw, INPUT_PULLUP); //INPUT_PULLUP para habilitar la resistencia interna del Arduino.
} //Fin setup
//**************************************************************************************
void loop() {
  
  // LIMPIEZA DE BANDERAS
  // Se reinicia el byte a 00000000 en cada ciclo para
  //evitar que los estados anteriores queden guardados.
  sensors.pirFlags = 0;

  // LECTURA Y EMPAQUETADO DE SENSORES DE MOVIMIENTO
  // Si el PIR detecta movimiento, se usa un OR lógico para poner en '1' un bit específico.
  if (digitalRead(pir1)) sensors.pirFlags |= 0x01; 	//Monitoreando sensor Sala
  if (digitalRead(pir2)) sensors.pirFlags |= 0x02;	//Monitoreando senroe Cocina
  if (digitalRead(pir3)) sensors.pirFlags |= 0x04;	//Monitoreando sensor Patio

  // LECTURA DE SEGURIDAD PERIMETRAL
  // Como usamos INPUT_PULLUP, un valor LOW significa que el imán está cerrando el circuito a tierra (Puerta cerrada).
  // La expresión booleana convierte ese LOW físico en un '1' lógico (Verdadero = Cerrada).
  sensors.puerta = (digitalRead(sw) == LOW);

  // LECTURA Y CONVERSIÓN DE TEMPERATURA TMP36
  // Se convierte el valor del ADC (0-1023) a Voltaje (0-5V).
  float v = analogRead(tempPin) * (5.0 / 1023.0);
  //Fórmula del TMP36: 10mV por grado con un offset de 500mV.
  sensors.temp = (v - 0.5) * 100;

  delay(100);
} //Fin loop

//Función que hace la rutina de servicio de Interrupción para el I2C
void enviar() {
  // Se hace un casting de la estructura a un puntero de bytes (byte*)
  // y se envía el bloque de memoria completo. 
  // La informacion se reconstruye en el MASTER
  Wire.write((byte*)&sensors, sizeof(SensorData));
}//Fin enviar