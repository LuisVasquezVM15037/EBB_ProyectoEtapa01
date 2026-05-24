//UNIVERSIDAD DE EL SALVADOR
//FACULTAD DE INGENIERIA Y ARQUITECTURA
//SISTEMAS EMBEBIDOS CICLO 01 - 2025
//PROYECTO ETAPA 1

//MAESTRO

//Incluyendo las librerias necesarias al proyecto
#include <Wire.h>
#include <Adafruit_LiquidCrystal.h>
#include <Keypad.h>
#include <Servo.h>
#include <stdint.h>

//Creando instancias globales
Adafruit_LiquidCrystal lcd(0);
Servo servoPuerta;

// --- ESTRUCTURA
// Define exactamente cómo llega la información desde el Esclavo.
// Toda la informacion empaquetada en una estructura de 4 bytes
struct SensorData {
  int16_t temp;
  uint8_t pirFlags;
  uint8_t puerta;
};

// Instancia para guardar los datos recibidos
SensorData incoming;

// Definición de pines en constantes globales
const int pinServo = 12; //Servomotor que activa cerradura de puerta
const int pinCochera = 13; //Motor de puerta Cochera
const int pinBuzzer = 11; //Alarma
const int pinClima = A3; //Ventilador AC

const int pinSala = A0; //Pin Foco Sala
const int pinCocina = A1; //Pin Foco Cocina
const int pinPatio = A2; //Pin Foco Patio

// --- CONFIGURACIÓN DEL KEYPAD ---
const byte ROWS = 4, COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};

//Declaracion de pines donde se conecta el keypad
byte rowPins[ROWS] = {2,3,4,5};
byte colPins[COLS] = {6,7,8,9};

Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// --- GESTIÓN DE CLAVE DE ACCESO ---
char clave[] = "1234"; // Contraseña maestra
char inputClave[5]; // Buffer para almacenar las teclas presionadas
byte indexClave = 0; // Puntero de posición del buffer

// --- MÁQUINA DE ESTADOS ---
// Define los estados únicos en los que puede existir el sistema de seguridad.
enum State {DESARMADO, ARMANDO, ARMADO_TOTAL, ARMADO_NOCTURNO, PRE_ALERTA, ALERTA};
State estado = DESARMADO; //Estado por defecto

bool modoNocturno = false;  // Bandera para saber qué ruta tomar tras el retardo de salida

// --- TIMERS y BANDERAS PARA EJECUCIÓN ---
unsigned long tI2C = 0; // Temporizador de peticiones al Esclavo
unsigned long tLCD = 0; // Temporizador de refresco de pantalla
unsigned long tArmado = 0; // Temporizador de gracia para salir (5s)
unsigned long tCochera = 0; // Temporizador de operación del motor (3s)
unsigned long tPreAlerta = 0; // Temporizador de tiempo de entrada (10s)

//Para saber cual es la pocision o estado de la cochera ABIERTA O CERRADA
bool cocheraActiva = false; // Estado actual del motor
bool cocheraAbierta = false; // Memoria del estado del portón

//**********************************************************************************
void setup() {
  // Inicia I2C como Maestro
  Wire.begin();
  
  //Configuracion de LCD
  lcd.begin(16,2);
  lcd.setBacklight(1);

  //Inicializacion de servo Cerradura
  servoPuerta.attach(pinServo);
  servoPuerta.write(0); // Asegura que la casa inicie cerrada

  // Configuración de pines de salida
  pinMode(pinCochera, OUTPUT);
  pinMode(pinBuzzer, OUTPUT);
  pinMode(pinClima, OUTPUT);
  
  pinMode(pinSala, OUTPUT);
  pinMode(pinCocina, OUTPUT);
  pinMode(pinPatio, OUTPUT);

  //Bienvenida al sistema
  lcd.print("Sistema Iniciado");
  delay(1000);
} //Fin setup
//***************************************************************************************************
void loop() {
  //Aca se realiza el loop principal
  //Itera en cada funcion a máxima velocidad evaluando cada tarea sin detener el procesador.
  leerTeclado();
  leerI2C();
  controlClima();
  controlSeguridad();
  controlCochera();
  actualizarLCD();
  delay(10); //esta linea es solamente para efectos de minimizar el cuello de botella en el simulador y el navegador
} //Fin loop

// --- Funcion leerTeclado: Interface de usuario, teclado y acceso ---
void leerTeclado() {
  //instanciando
  char key = keypad.getKey();
  // Si no hay tecla presionada, aborta tarea ahorrando ciclos de CPU
  if (!key) return; 

  //Configurando tono teclas
  tone(pinBuzzer, 3000, 15);
	//Validar clave maestra
  if (key == '#') {
    inputClave[indexClave] = '\0'; // Cierra el C-String
	// Si la clave es correcta
      // Abre el servo de bienvenida SOLO si el sistema estaba asegurado previamente
    if (strcmp(inputClave, clave) == 0) {
      if (estado == ARMADO_TOTAL || estado == PRE_ALERTA || (estado == ALERTA && !modoNocturno)) {
        servoPuerta.write(90); //Se mueve servo
        delay(3000); //tiempo de espera, ya que en este momento no hay funciones criticas se puede omitir millis()
        servoPuerta.write(0); //cierra nuevamente
      }
      
      estado = DESARMADO;
      apagarAlarma(); //Se apaga la alarma
      
      //Si la clave es incorrecta se continua el tono y se muestra en pantalla
    } else {
      tone(pinBuzzer, 200, 500);
      lcd.setCursor(0, 1);
      lcd.print("ERROR CLAVE     ");
      delay(1000); 
    }
	//se reinicia el buffer
    indexClave = 0;
  }
  //Funcionalidad del Comando A: Armado Total (Nadie en casa, cuando se va de salida)
  else if (key == 'A') { 
    if (estado == DESARMADO) {
      estado = ARMANDO; // Inicia retardo de 5s para salir
      modoNocturno = false;
      tArmado = millis();
      indexClave = 0;
    }
  }
  //Funcionalidad del Comando B: Armado Nocturno (solo monitorea puerta y sensor de patio)
  else if (key == 'B') { 
    //Armado Nocturno Instantáneo
    if (estado == DESARMADO) {
      estado = ARMADO_NOCTURNO; // Armado instantáneo, no hay retardo de salida
      modoNocturno = true;
      indexClave = 0;
    }
  }
  //Funcionalidad del Comando C: Apertura/Cierre de cochera
  else if (key == 'C') { 
    // Memoria del Portón
    if (estado == DESARMADO && !cocheraActiva) {
      digitalWrite(pinCochera, HIGH);
      cocheraActiva = true;
      cocheraAbierta = !cocheraAbierta; // Invierte el estado
      tCochera = millis();
      
      // Actualización inmediata del display
      lcd.setCursor(0, 1);
      if (cocheraAbierta) lcd.print("Abriendo Cochera");
      else lcd.print("Cerrando Cochera");
    }
  }
  // Comando: Borrar entrada de teclado
  else if (key == '*') { 
    indexClave = 0;
    lcd.setCursor(0, 1);
    lcd.print("                "); 
  }
  else { // Cualquier tecla numérica diferente a # y *
    if (indexClave < 4) {// Evita Buffer Overflow
      inputClave[indexClave++] = key;
      
      // Muestra asteriscos para ocultar la contraseña real
      lcd.setCursor(0, 1);
      lcd.print("Clave: ");
      for (byte i = 0; i < indexClave; i++) {
        lcd.print("*");
      }
    }
  }
}

// --- Funcion leerI2C: LECTURA DE BUS I2C y ADQUISICIÓN DE DATOS ---
void leerI2C() {
  // Limita las peticiones a cada 300ms
  if (millis() - tI2C < 300) return;

  // Pide 4 bytes al Esclavo
  Wire.requestFrom(8, sizeof(SensorData));
  if (Wire.available()) {
    // Si hay datos los Guarda el bloque en memoria
    Wire.readBytes((byte*)&incoming, sizeof(SensorData));
  }
  tI2C = millis();
}

// --- Funcion controlClima: GESTIÓN DE CLIMA AUTOMATIZADO ---
void controlClima() {
  // Filtro de banda para Ignorae lecturas basura producidas por ruido I2C
  if (incoming.temp > 50 || incoming.temp < -10) return;

  // Seteo del Termostato digital con un umbral de 28°C para Encender/Apagar ventilador
  if (incoming.temp > 28) digitalWrite(pinClima, HIGH);
  else digitalWrite(pinClima, LOW);
}

// --- Funcion controSeguridad: LÓGICA DE SEGURIDAD ---
void controlSeguridad() {

  //Solo para efectos de eliminar cuello de botella en simulador
  static bool ultimoEstadoBuzzer = false;
  // Tiempo de Gracia para Salir (4 segundos)
  if (estado == ARMANDO && millis() - tArmado > 4000) {
    estado = ARMADO_TOTAL;
  }

  // Conteo de Entrada (PRE_ALERTA) de 10 Segundos
  if (estado == PRE_ALERTA) {
    // Tono de advertencia intermitente (1 vez por segundo)
    /*
    if ((millis() / 500) % 2 == 0) tone(pinBuzzer, 2000);
    else noTone(pinBuzzer); */
    //
    bool sonarBuzzer = ((millis() / 500) % 2 == 0);
    if (sonarBuzzer != ultimoEstadoBuzzer) {
      if (sonarBuzzer) tone(pinBuzzer, 2000);
      else noTone(pinBuzzer);
      ultimoEstadoBuzzer = sonarBuzzer;
    }
	//
    // Si expiran los 10 segundos sin desarmar dispara Alerta
    if (millis() - tPreAlerta > 10000) {
      estado = ALERTA;
    }
    return; // Evita evaluar más sensores mientras corre el tiempo
  }

  // Estado Crítico: ALERTA ACTIVA (Intrusión Confirmada)
  if (estado == ALERTA) {
    bool sonarSirenaAlta = ((millis() / 250) % 2 == 0);
    if (sonarSirenaAlta != ultimoEstadoBuzzer) {
      if (sonarSirenaAlta) tone(pinBuzzer, 1500);
      else tone(pinBuzzer, 800);
      ultimoEstadoBuzzer = sonarSirenaAlta;
    }
    /*
    if ((millis() / 250) % 2 == 0) tone(pinBuzzer, 1500);
    else tone(pinBuzzer, 800); */
    
    // Enciende sistema de iluminación para disuasión visual y exposición
    digitalWrite(pinSala, HIGH);
    digitalWrite(pinCocina, HIGH);
    digitalWrite(pinPatio, HIGH);
    return; 
  }

  // Evaluación Activa de Sensores (Solo cuando el sistema vigila)
  if (estado == ARMADO_TOTAL || estado == ARMADO_NOCTURNO) {
    
    //Se usan operaciones AND (&) para extraer el estado individual
    //de cada PIR que el Esclavo empaquetó en un solo byte.
    bool movSala = incoming.pirFlags & 0x01;
    bool movCocina = incoming.pirFlags & 0x02;
    bool movPatio = incoming.pirFlags & 0x04;
    bool puertaAbierta = !incoming.puerta;

    if (estado == ARMADO_TOTAL) {
      // Si se detecta cualquier movimiento en armado total, inicia tiempo de entrada
      if (movSala || movCocina || movPatio || puertaAbierta) {
        estado = PRE_ALERTA; //Da la oportunidad de desarmar
        tPreAlerta = millis(); // Inicia cronómetro de 10s
      }
      // Monitoreo parcial: Ignora Sala y Cocina para permitir el tránsito interno
    } else if (estado == ARMADO_NOCTURNO) {
      // Si se detecta patio o puerta en la noche, alerta INSTANTANEA
      if (movPatio || puertaAbierta) {
        estado = ALERTA; 
      }
    }
  }
}

// --- Funcion controlCochera: APAGADO DE MOTORES ---
void controlCochera() {
  // Apaga el motor automáticamente tras 3.5 segundos de operación
  if (cocheraActiva && millis() - tCochera > 3500) {
    digitalWrite(pinCochera, LOW);
    cocheraActiva = false;
  }
}

// --- Funcion actualizarLCD: INTERFAZ VISUAL ---
void actualizarLCD() {
  // Pausa actualizaciones si el motor está operando o el usuario teclea
  if (millis() - tLCD < 1000 || indexClave > 0 || cocheraActiva) return;

  //Muestra temperatura actual
  lcd.clear();
  lcd.print("T:");
  lcd.print(incoming.temp);
  lcd.print("C");
  
  // Movemos el cursor a la columna 8
  lcd.setCursor(8, 0);
  // Leemos el estado real del pin físico del ventilador
  if (digitalRead(pinClima) == HIGH) {
    lcd.print(" AC:ON ");
  } else {
    lcd.print(" AC:OFF");
  }
 //Movemos el cursor a la segunda fila para los estados
  lcd.setCursor(0,1);
  
// Muestra el estado actual de la Máquina de Estados
  if (estado == DESARMADO) lcd.print("DESARMADO       ");
  else if (estado == ARMANDO) lcd.print("SALIENDO...     ");
  else if (estado == ARMADO_TOTAL) lcd.print("ARMADO TOTAL    ");
  else if (estado == ARMADO_NOCTURNO) lcd.print("ARMADO NOCHE    ");
  else if (estado == PRE_ALERTA) {
    // Cuenta regresiva visual de los 10 segundos
    int tiempoRestante = 10 - ((millis() - tPreAlerta) / 1000);
    lcd.print("INGRESE CLAVE:");
    lcd.print(tiempoRestante);
  }
  else if (estado == ALERTA) lcd.print("! INTRUSO !     ");

  tLCD = millis();
}

// --- FUNCIONES AUXILIARES ---

//Retorna las salidas físicas a su estado de reposo tras un desarme.
void apagarAlarma() {
  noTone(pinBuzzer);
  digitalWrite(pinSala, LOW);
  digitalWrite(pinCocina, LOW);
  digitalWrite(pinPatio, LOW);
  
  lcd.setCursor(0, 1);
  lcd.print("                "); // Limpia la segunda fila
}