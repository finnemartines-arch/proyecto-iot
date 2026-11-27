// Genera el informe final de AirUTS (Word)
const fs = require('fs');
const path = require('path');
const {
  Document, Packer, Paragraph, TextRun, HeadingLevel, AlignmentType, Table, TableRow, TableCell,
  WidthType, ShadingType, BorderStyle, ImageRun, LevelFormat, PageBreak, Footer, PageNumber, TableOfContents
} = require('docx');

const IMG = path.join(__dirname, '..', 'img');
const FONT = 'Arial', AZUL = '1F4E79', W = 9360;

const r = (text, o = {}) => new TextRun({ text, font: FONT, size: 22, ...o });
const p = (c, o = {}) => new Paragraph({ spacing: { after: 120, line: 300 }, ...o, children: typeof c === 'string' ? [r(c)] : c });
const pb = (b, t) => p([r(b, { bold: true }), r(t)]);
const h1 = t => new Paragraph({ heading: HeadingLevel.HEADING_1, children: [new TextRun(t)] });
const h2 = t => new Paragraph({ heading: HeadingLevel.HEADING_2, children: [new TextRun(t)] });
const h3 = t => new Paragraph({ heading: HeadingLevel.HEADING_3, children: [new TextRun(t)] });
const li = (c, ref = 'vinetas') => new Paragraph({ numbering: { reference: ref, level: 0 }, spacing: { after: 60, line: 290 }, children: typeof c === 'string' ? [r(c)] : c });
let nLista = 0;
const lista = (items) => { const ref = 'num' + (nLista++ % 12); return items.map(t => li(t, ref)); };
const vin = items => items.map(t => li(t));
const code = lines => lines.map((l, i) => new Paragraph({ spacing: { after: i === lines.length - 1 ? 160 : 0 },
  shading: { type: ShadingType.CLEAR, fill: 'F2F2F2', color: 'auto' }, indent: { left: 200 },
  children: [new TextRun({ text: l || ' ', font: 'Consolas', size: 18 })] }));

const borde = { style: BorderStyle.SINGLE, size: 4, color: 'BFBFBF' };
const bordes = { top: borde, bottom: borde, left: borde, right: borde };
function tabla(cols, filas) {
  const celda = (txt, w, head) => new TableCell({ borders: bordes, width: { size: w, type: WidthType.DXA },
    margins: { top: 50, bottom: 50, left: 90, right: 90 },
    shading: head ? { type: ShadingType.CLEAR, fill: AZUL, color: 'auto' } : undefined,
    children: [new Paragraph({ children: [new TextRun({ text: String(txt), font: FONT, size: 18, bold: head, color: head ? 'FFFFFF' : '000000' })] })] });
  return new Table({ width: { size: cols.reduce((a, c) => a + c.w, 0), type: WidthType.DXA }, columnWidths: cols.map(c => c.w),
    rows: [new TableRow({ tableHeader: true, children: cols.map(c => celda(c.t, c.w, true)) }),
      ...filas.map(f => new TableRow({ cantSplit: true, children: f.map((v, i) => celda(v, cols[i].w, false)) }))] });
}
const espacio = () => new Paragraph({ spacing: { after: 80 }, children: [] });

let nFig = 0;
function figura(archivo, pie, ancho = 600) {
  nFig++;
  const ruta = path.join(IMG, archivo), out = [];
  if (fs.existsSync(ruta)) {
    const buf = fs.readFileSync(ruta);
    const esPng = archivo.endsWith('.png');
    let w, h;
    if (esPng) { w = buf.readUInt32BE(16); h = buf.readUInt32BE(20); }
    else { const s = require('child_process').execSync(`python3 -c "from PIL import Image;print(*Image.open('${ruta}').size)"`).toString().trim().split(' '); w = +s[0]; h = +s[1]; }
    out.push(new Paragraph({ alignment: AlignmentType.CENTER, spacing: { before: 120, after: 60 }, keepNext: true,
      children: [new ImageRun({ type: esPng ? 'png' : 'jpg', data: buf, transformation: { width: ancho, height: Math.round(ancho * h / w) } })] }));
  } else {
    out.push(new Paragraph({ alignment: AlignmentType.CENTER, spacing: { before: 120, after: 60 }, keepNext: true, border: bordes,
      children: [r(`[ Insertar captura: ${pie} ]`, { italics: true, color: '808080' })] }));
  }
  out.push(new Paragraph({ alignment: AlignmentType.CENTER, spacing: { after: 200 },
    children: [r(`Figura ${nFig}. `, { bold: true, size: 18 }), r(pie, { italics: true, size: 18 })] }));
  return out;
}

const C = [
  // ======================= PORTADA =======================
  new Paragraph({ spacing: { before: 2000, after: 200 }, alignment: AlignmentType.CENTER,
    children: [new TextRun({ text: 'AirUTS', font: FONT, size: 64, bold: true, color: AZUL })] }),
  new Paragraph({ alignment: AlignmentType.CENTER, spacing: { after: 200 },
    children: [new TextRun({ text: 'Sistema IoT de monitoreo ambiental de aulas de las UTS', font: FONT, size: 32, bold: true })] }),
  new Paragraph({ alignment: AlignmentType.CENTER, spacing: { after: 700 },
    children: [r('Informe final del proyecto integrador: temperatura, humedad, luminosidad, humo/gas y ocupación', { size: 24 })] }),
  ...['Johann Camilo Martínez Serrano', 'Edinson Alexis Moreno Afanador'].map(n => new Paragraph({ alignment: AlignmentType.CENTER, spacing: { after: 60 }, children: [r(n, { size: 24 })] })),
  new Paragraph({ alignment: AlignmentType.CENTER, spacing: { before: 200, after: 60 }, children: [r('Equipo MQTT: johann_alexis', { size: 22, color: '595959' })] }),
  new Paragraph({ alignment: AlignmentType.CENTER, spacing: { before: 600, after: 60 }, children: [r('Docente: Eliecer Montero Ojeda', { size: 24 })] }),
  ...['Internet de las Cosas (TSI519)', 'Tecnología en Desarrollo de Sistemas Informáticos', 'Unidades Tecnológicas de Santander (UTS)', 'Bucaramanga, noviembre de 2026']
    .map(t => new Paragraph({ alignment: AlignmentType.CENTER, spacing: { after: 60 }, children: [r(t, { size: 24 })] })),
  new Paragraph({ children: [new PageBreak()] }),
  new Paragraph({ heading: HeadingLevel.HEADING_1, children: [new TextRun('Contenido')] }),
  new TableOfContents('Contenido', { hyperlink: true, headingStyleRange: '1-2' }),
  new Paragraph({ children: [new PageBreak()] }),

  // ======================= 1 =======================
  h1('1. Resumen'),
  p('AirUTS es un nodo IoT de bajo costo, basado en un NodeMCU ESP8266, que mide en el aula la temperatura y la humedad (DHT11), la luminosidad (LDR), la presencia de humo o gases combustibles (MQ-2) y la ocupación (HC-SR04). Dentro del salón avisa con un semáforo de LEDs y un buzzer, que funcionan aunque se caiga la red. Además publica los datos por MQTT en Adafruit IO, desde donde se pueden encender el LED rojo y el buzzer a distancia.'),
  p('Un programa en Python copia los datos de la nube a una base de datos local SQLite, para conservar un histórico propio sin el límite de 30 días del plan gratuito. Otro programa calcula un umbral dinámico (promedio ± 2 desviaciones estándar) para detectar anomalías relativas al comportamiento normal de cada aula. Grafana reúne todo en un dashboard con tendencias, comparativa entre dos aulas, agregaciones diarias, indicadores de estado y alertas.'),
  p('El proyecto se construyó semana a semana a lo largo del curso. Este informe consolida esas entregas (semanas 1 a 15) en un solo sistema funcional y documentado.'),

  // ======================= 2 =======================
  h1('2. Planteamiento del problema'),
  p('El problema central es el disconfort en las aulas de las UTS por condiciones ambientales inadecuadas que nadie mide: calor, humedad fuera de rango, poca luz y aire viciado. En Bucaramanga las aulas registraron durante las pruebas entre 31 y 33 °C, por encima del rango de confort.'),
  tabla([{ t: 'Nivel del árbol', w: 2200 }, { t: 'Elementos', w: 7160 }], [
    ['Efectos', 'Fatiga y somnolencia · baja concentración y rendimiento · mala comunicación docente–estudiante · decisiones de mantenimiento sin datos'],
    ['Problema central', 'Disconfort en el aula por condiciones ambientales inadecuadas y no monitoreadas'],
    ['Causas', 'Falta de monitoreo continuo · ventilación insuficiente · alta ocupación · iluminación deficiente · ausencia de umbrales de referencia'],
  ]),
  espacio(),
  p('AirUTS ataca la causa raíz, la falta de monitoreo: vuelve visibles las variables del aula en el propio salón (semáforo) y a distancia (Adafruit IO y Grafana), y genera alertas cuando algo se sale de lo normal.'),
  h2('2.1 Actores'),
  tabla([{ t: 'Actor', w: 2400 }, { t: 'Qué espera del sistema', w: 6960 }], [
    ['Docente', 'Saber al entrar si el aula está en condiciones; ver el semáforo durante la clase'],
    ['Estudiantes', 'Un ambiente cómodo para concentrarse; aviso cuando hay que ventilar o encender luces'],
    ['Planta física', 'Histórico por aula y por día para priorizar mantenimiento (aires, luminarias, ventilación)'],
    ['Coordinación académica', 'Alertas cuando un aula sale de su comportamiento normal, sin vigilar el tablero todo el día'],
  ]),

  // ======================= 3 =======================
  h1('3. Objetivos'),
  pb('Objetivo general. ', 'Desarrollar un sistema IoT que monitoree en tiempo real la temperatura, la humedad, la luminosidad, la presencia de humo o gas y la ocupación de las aulas de las UTS, con alertas locales y remotas, almacenamiento histórico y visualización en un dashboard.'),
  p([r('Objetivos específicos.', { bold: true })]),
  ...lista([
    'Integrar en un nodo ESP8266 los sensores DHT11, LDR, MQ-2 y HC-SR04, con un semáforo local de LEDs y buzzer.',
    'Implementar una lógica de control con histéresis que funcione aunque no haya conexión a internet.',
    'Conectar el nodo de forma autenticada a Adafruit IO por MQTT, con control remoto de actuadores y detección de desconexión (LWT).',
    'Almacenar el histórico en una base de datos local con un script de ingesta en Python, verificando que los datos persisten.',
    'Construir un dashboard en Grafana con tendencias, comparativa entre aulas, agregaciones diarias e indicadores de estado.',
    'Implementar alertas inteligentes con umbral dinámico estadístico (promedio ± 2σ) y aplicar patrones de diseño creacionales y estructurales.',
  ]),

  // ======================= 4 =======================
  h1('4. Evolución del proyecto semana a semana'),
  p('Cada semana del curso aportó una pieza del sistema final. La tabla resume esa evolución; el código de cada etapa se conserva en la carpeta firmware/historico del repositorio.'),
  tabla([{ t: 'Sem.', w: 700 }, { t: 'Tema', w: 2300 }, { t: 'Entrega del equipo', w: 3560 }, { t: 'Qué quedó en el sistema final', w: 2800 }], [
    ['1–6', 'Fundamentos IoT, requisitos, sensores', 'Árbol de problemas, actores, DHT11 + LDR + HC-SR04 en el monitor serial (parcial del corte I)', 'Variables y sensores del nodo'],
    ['7', 'Comunicación serial y depuración', 'Monitor serial a 115200 con validación y alertas fuera de rango', 'Tabla en el monitor serial; filtro de lecturas imposibles'],
    ['8', 'Lógica de control', 'Ventilación inteligente: LED rojo/verde y buzzer según 28 °C', 'Semáforo local con histéresis'],
    ['9', 'Conexión WiFi', 'IP, MAC y RSSI; diagnóstico de fallos y reconexión', 'Reconexión automática sin bloquear el semáforo'],
    ['10', 'HTTP vs MQTT', 'Publicación en broker.hivemq.com con tópicos aula/uts/johann_alexis; QoS', 'MQTT como protocolo; QoS 1 en comandos; LWT'],
    ['11', 'Diseño AirUTS v1', 'Documento AirUTS, nodo con MQ-135 y tablero web propio', 'Arquitectura por capas y patrones de diseño'],
    ['12', 'Adafruit IO / Blynk', 'Feeds, dashboard y control remoto de LED rojo y buzzer', 'Feeds led-rojo y buzzer; dashboard móvil'],
    ['13', 'Automatización (IFTTT)', 'LDR en Adafruit IO; notificación al celular si luz < 100 lux', 'Feed de luminosidad; lección: polling cada hora'],
    ['14', 'Almacenamiento avanzado', 'Python + SQLite; 282 lecturas persistieron tras reiniciar el PC', 'ingesta.py y base datos_iot.db'],
    ['15', 'Visualización y alertas dinámicas', 'Grafana con 8 paneles y umbral dinámico; anomalía de 45 °C detectada', 'Dashboard final y alertas_dinamicas.py'],
  ]),

  // ======================= 5 =======================
  h1('5. Arquitectura del sistema'),
  p('AirUTS sigue la arquitectura IoT de cuatro capas. La decisión de alarmar se toma en el borde, dentro del aula, para que el semáforo funcione aunque falle el WiFi; la nube distribuye los datos y los comandos; el PC local guarda el histórico y calcula las alertas; Grafana presenta la información.'),
  ...figura('arquitectura.png', 'Arquitectura de AirUTS por capas: percepción, red y nube, almacenamiento y análisis, aplicación.', 620),
  tabla([{ t: 'Capa', w: 2300 }, { t: 'Componentes', w: 3700 }, { t: 'Protocolo / formato', w: 3360 }], [
    ['Percepción', 'NodeMCU ESP8266, DHT11, LDR, MQ-2, HC-SR04, LEDs, buzzer', 'GPIO, ADC 10 bits, protocolo 1-wire del DHT'],
    ['Red y nube', 'Router WiFi, Adafruit IO (broker MQTT + dashboard)', 'WiFi 2.4 GHz, MQTT 3.1.1 sobre TCP 1883'],
    ['Almacenamiento y análisis', 'ingesta.py, SQLite, alertas_dinamicas.py, simulador del Aula B', 'API REST HTTPS de Adafruit IO, SQL'],
    ['Aplicación', 'Grafana 13 + plugin SQLite; dashboard de Adafruit IO', 'HTTP local (puerto 3000)'],
  ]),

  // ======================= 6 =======================
  h1('6. Hardware'),
  h2('6.1 Lista de materiales'),
  tabla([{ t: 'Componente', w: 3200 }, { t: 'Función', w: 4160 }, { t: 'Alimentación', w: 2000 }], [
    ['NodeMCU 1.0 (ESP8266, ESP-12E)', 'Microcontrolador con WiFi', 'USB 5 V'],
    ['DHT11', 'Temperatura (0–50 °C, ±2 °C) y humedad (20–90 %, ±5 %)', '3,3 V'],
    ['LDR + resistencia 10 kΩ', 'Luminosidad (divisor de voltaje)', '3,3 V'],
    ['Módulo MQ-2', 'Humo y gases combustibles (salida digital por umbral)', '5 V (VIN)'],
    ['HC-SR04', 'Presencia / paso de personas', '5 V (VIN)'],
    ['LED verde + 330 Ω, LED rojo + 240 Ω', 'Semáforo local', 'Pines GPIO'],
    ['Buzzer activo', 'Alarma sonora', 'Pin GPIO'],
    ['Resistencias 1 kΩ, 2 kΩ, 10 kΩ, 20 kΩ', 'Divisores de 5 V a 3,3 V (ECHO y DO)', '—'],
  ]),
  h2('6.2 Conexiones'),
  tabla([{ t: 'Señal', w: 2600 }, { t: 'Pin NodeMCU', w: 2000 }, { t: 'Nota', w: 4760 }], [
    ['DHT11 DATA', 'D5 (GPIO14)', 'El módulo trae resistencia pull-up'],
    ['LDR (punto medio del divisor)', 'A0', 'Única entrada analógica del ESP8266'],
    ['MQ-2 DO', 'D0 (GPIO16)', 'Divisor 1 kΩ / 2 kΩ porque el módulo trabaja a 5 V'],
    ['HC-SR04 TRIG', 'D6 (GPIO12)', 'Pulso de 10 µs'],
    ['HC-SR04 ECHO', 'D7 (GPIO13)', 'Divisor 1 kΩ / 2 kΩ obligatorio: ECHO sale a 5 V'],
    ['LED verde / LED rojo', 'D1 (GPIO5) / D2 (GPIO4)', '330 Ω / 240 Ω a GND'],
    ['Buzzer activo', 'D8 (GPIO15)', 'D8 debe estar en bajo al arrancar; el buzzer a GND lo cumple'],
  ]),
  espacio(),
  pb('Una sola entrada analógica. ', 'El ESP8266 tiene un único ADC (A0). Se reservó para la LDR, porque la luminosidad se grafica y se usa en las alertas dinámicas. El MQ-2 se conecta por su salida digital DO: el comparador del módulo la activa cuando la concentración de humo o gases combustibles (GLP, propano, alcohol) supera el nivel fijado con su potenciómetro. Así se obtiene la alerta de aire contaminado sin hardware adicional. En el diseño de la semana 11 se planteó un MQ-135 (calidad del aire general); en el montaje final se usó el MQ-2 disponible, que se conecta igual. Para medir la concentración en ppm se necesitaría un convertidor ADS1115, que queda como trabajo futuro.'),
  pb('Resistencia de los LED. ', 'Con un LED de 2 V y el pin a 3,3 V, R = (3,3 − 2,0) / I. Para no superar los 12 mA por pin del ESP8266 se usaron 240 Ω (LED rojo, I = 1,3 / 240 = 5,4 mA) y 330 Ω (LED verde, I = 1,3 / 330 = 3,9 mA), suficientes para que los LED se vean con claridad.'),
  ...figura('final_montaje.jpg', 'Montaje final del nodo AirUTS en la protoboard.', 420),

  // ======================= 7 =======================
  h1('7. Firmware del nodo'),
  p('El firmware final (firmware/AirUTS_nodo/AirUTS_nodo.ino) está organizado en clases que aplican patrones de diseño (sección 12). El loop() no usa delay(): cada tarea corre con su propio temporizador basado en millis(), para que el semáforo y los comandos remotos respondan aunque la conexión esté caída.'),
  tabla([{ t: 'Tarea', w: 2300 }, { t: 'Periodo', w: 1600 }, { t: 'Qué hace', w: 5460 }], [
    ['Puerta (HC-SR04)', '150 ms', 'Mide la distancia; cuenta un paso por flanco y marca el aula ocupada 5 min'],
    ['Luz (LDR)', '1 s', 'Promedia 10 muestras del ADC y las convierte a lux'],
    ['Clima (DHT11)', '2 s', 'A través del proxy, que respeta el tiempo mínimo del sensor y descarta lecturas imposibles'],
    ['Semáforo', 'cada vuelta', 'Evalúa el nivel con histéresis y actualiza LEDs y buzzer'],
    ['Comandos', 'cada vuelta', 'Lee los feeds led-rojo y buzzer (QoS 1)'],
    ['Monitor serial', '2 s', 'Imprime la tabla de la semana 7'],
    ['Telemetría', '20 s', 'Publica luz, temperatura, humedad, aire y ocupación en Adafruit IO'],
    ['Conexión MQTT', '5 s si cae', 'Reintenta sin bloquear; al conectar publica online y pide el último estado de los interruptores'],
  ]),
  h2('7.1 Lógica de control y semáforo'),
  p('El nivel del aula es el peor entre sus variables. La temperatura usa histéresis de 0,5 °C: para subir de nivel debe superar el umbral, y para bajar debe quedar medio grado por debajo, lo que evita que el LED y el buzzer se activen y desactiven rápidamente en el borde (pregunta de reflexión de la semana 8).'),
  tabla([{ t: 'Condición', w: 3600 }, { t: 'Nivel', w: 1500 }, { t: 'Indicación', w: 4260 }], [
    ['Temperatura > 32 °C o humo/gas detectado (MQ-2)', 'CRÍTICO', 'LED rojo fijo; buzzer intermitente si dura más de 30 s'],
    ['Temperatura > 28 °C', 'MODERADO', 'LED rojo parpadeando'],
    ['Humedad < 30 % o > 70 %', 'MODERADO', 'LED rojo parpadeando'],
    ['Aula ocupada y luz < 150 lux', 'MODERADO', 'LED rojo parpadeando'],
    ['Todo en rango', 'BUENO', 'LED verde fijo'],
    ['MQ-2 calentando (2 min)', '—', 'LED verde parpadeando; el aire aún no cuenta'],
  ]),
  h2('7.2 Control remoto y resiliencia'),
  ...vin([
    'Interruptor led-rojo en Adafruit IO: ON enciende el LED rojo; OFF lo devuelve al modo automático.',
    'Interruptor buzzer: ON hace sonar el buzzer; OFF lo apaga y silencia la alarma automática durante 10 minutos.',
    'Al reconectarse, el nodo publica en led-rojo/get y buzzer/get para recibir el último estado de los interruptores (prueba de resiliencia de la semana 12).',
    'Last Will and Testament (LWT): si el nodo se desconecta sin aviso, el broker publica offline en el feed estado-a.',
    'WiFi.setAutoReconnect y reintentos de MQTT cada 5 s sin bloquear; el semáforo sigue funcionando sin internet.',
  ]),
  ...figura('final_serial.png', 'Monitor serial del firmware final: tabla de variables, nivel del semáforo y comandos remotos recibidos.'),

  // ======================= 8 =======================
  h1('8. Comunicación MQTT y Adafruit IO'),
  pb('Por qué MQTT. ', 'Frente a HTTP, MQTT mantiene una conexión abierta y envía mensajes de pocos bytes, sin cabeceras grandes en cada envío; usa el modelo publicar/suscribir, de modo que el nodo no necesita conocer a los consumidores; y permite recibir comandos al instante sin que el nodo pregunte. Por eso es el protocolo del nodo. HTTP (API REST) se usa solo donde conviene consultar por lotes: la ingesta hacia SQLite.'),
  tabla([{ t: 'Feed', w: 1900 }, { t: 'Dirección', w: 1800 }, { t: 'QoS', w: 700 }, { t: 'Contenido y justificación', w: 4960 }], [
    ['temperatura-a', 'Nodo → nube', '0', '°C cada 20 s; perder una lectura no es grave porque llega otra'],
    ['humedad-a', 'Nodo → nube', '0', '% cada 20 s'],
    ['luminosidad', 'Nodo → nube', '0', 'lux cada 20 s (mismo feed de la semana 13)'],
    ['aire-a', 'Nodo → nube', '0', '0 = bueno, 1 = contaminado'],
    ['ocupacion-a', 'Nodo → nube', '0', '0 = libre, 1 = ocupada'],
    ['estado-a', 'Nodo → nube', '0', 'online al conectar; offline por LWT'],
    ['led-rojo', 'Nube → nodo', '1', 'Comando: debe llegar al menos una vez'],
    ['buzzer', 'Nube → nodo', '1', 'Comando: debe llegar al menos una vez'],
    ['temperatura-b', 'Simulador → nube', '—', 'Aula B simulada (API REST)'],
  ]),
  espacio(),
  p('Los tópicos siguen la forma usuario/feeds/nombre que exige Adafruit IO. En la semana 10 se usó la jerarquía aula/uts/johann_alexis/... en el broker público de HiveMQ; Adafruit IO reemplaza ese broker por uno autenticado con usuario y AIO Key, sin cambiar la lógica del nodo.'),
  pb('Presupuesto de datos. ', 'El plan gratuito de Adafruit IO permite 30 datos por minuto y 10 feeds. El nodo envía 5 datos cada 20 s (15 por minuto) y el simulador 4 por minuto: 19 en total, con margen. Se usan 9 feeds.'),
  ...figura('final_adafruit.png', 'Dashboard de Adafruit IO con los valores en tiempo real y los interruptores de LED rojo y buzzer.'),

  // ======================= 9 =======================
  h1('9. Almacenamiento histórico'),
  p('Adafruit IO gratuito conserva los datos solo 30 días. Para tener un histórico propio, ingesta.py consulta cada 30 s la API REST de Adafruit IO y guarda las lecturas en SQLite. SQLite viene incluido en Python, no requiere instalar un servidor y guarda todo en un solo archivo (datos_iot.db); la guía aceptaba SQLite como alternativa a InfluxDB.'),
  tabla([{ t: 'Tabla', w: 2400 }, { t: 'Campos', w: 4200 }, { t: 'Uso', w: 2760 }], [
    ['lecturas', 'id_adafruit (PK), feed, valor, fecha_utc, fecha_local, guardado_en', 'Todas las lecturas de todos los feeds'],
    ['umbrales_dinamicos', 'ts, feed, promedio, desviacion, umbral_sup, umbral_inf, muestras, ultimo, z, estado', 'Banda dinámica calculada cada minuto'],
    ['alertas', 'id_adafruit (PK), ts, fecha_local, valor, tipo, umbral, promedio, desviacion, feed', 'Anomalías detectadas'],
  ]),
  espacio(),
  ...vin([
    'Sin duplicados: el id de Adafruit es la clave primaria y se inserta con INSERT OR IGNORE.',
    'Persistencia: cada ciclo hace commit, por lo que los datos quedan escritos en disco.',
    'Filtro de calidad: se descartan lecturas imposibles (por ejemplo 0,8 °C y 0 % que el DHT11 entrega al arrancar).',
  ]),
  pb('Prueba de persistencia (semana 14). ', 'Se guardaron 282 lecturas (9:37 a. m.), se reinició el PC y la consulta devolvió las mismas 282 (9:56 a. m.); al reanudar la ingesta entraron solo las 41 nuevas, para un total de 323, sin duplicados.'),
  ...figura('s14_antes.png', 'Resumen de la base de datos antes del reinicio: 282 lecturas.', 470),
  ...figura('s14_despues.png', 'Resumen después de reiniciar el PC: siguen las 282 lecturas.', 470),

  // ======================= 10 =======================
  h1('10. Visualización en Grafana'),
  p('Grafana 13.3.1 se ejecuta en el PC con el plugin frser-sqlite-datasource, que lee directamente datos_iot.db. El dashboard final se actualiza cada 30 segundos, muestra por defecto las últimas 24 horas y está exportado como grafana/dashboard_airuts.json.'),
  tabla([{ t: 'Panel', w: 3600 }, { t: 'Tipo', w: 1500 }, { t: 'Para qué sirve', w: 4260 }], [
    ['Estado de Temp. A, Temp. B, Humedad y Luz', 'Gauge', 'Cuántas σ se aleja el valor actual de su promedio: verde < 1σ, amarillo 1–2σ, rojo > 2σ'],
    ['Calidad del aire y Ocupación', 'Stat', 'Último valor del MQ-2 (Buena/Contaminado) y del HC-SR04 (Libre/Ocupada)'],
    ['Temperatura y humedad actual', 'Stat', 'Valor actual con colores por umbral de confort'],
    ['Tendencia de temperatura y luminosidad', 'Time series', 'Comportamiento de las últimas 24 h con doble eje (°C y lux)'],
    ['Comparativa Aula A vs Aula B', 'Time series', 'Diferencia de temperatura entre dos aulas'],
    ['Humedad relativa', 'Time series', 'Humedad con la franja de confort 30–70 %'],
    ['Aire y ocupación en el tiempo', 'State timeline', 'Cuándo estuvo el aula ocupada y cuándo el aire fue malo'],
    ['Agregaciones diarias (última semana)', 'Table', 'Promedio, máximo, mínimo y lecturas por día y variable'],
    ['Alertas dinámicas', 'Table', 'Historial de anomalías con tipo, valor y umbral cruzado'],
    ['Umbral dinámico de $variable', 'Time series', 'Lectura frente a su banda ± 2σ; la variable se elige en el selector superior'],
  ]),
  ...figura('final_grafana.png', 'Dashboard final de AirUTS en Grafana.'),
  ...figura('s15_dashboard_final.png', 'Dashboard de la semana 15 con la anomalía inyectada de 45 °C (pico rojo a las 11:00).'),

  // ======================= 11 =======================
  h1('11. Alertas inteligentes con umbral dinámico'),
  h2('11.1 Limitación del umbral fijo'),
  p('En la semana 13 la alerta se disparaba con un umbral fijo de 100 lux mediante IFTTT. Ese enfoque tiene dos problemas: no se adapta al lugar (en un aula que normalmente tiene 1.000 lux, una caída a 600 lux es anómala y el umbral fijo no la ve; en un aula oscura alertaría todo el tiempo), y en el plan gratuito IFTTT revisa el feed solo una vez por hora y ya no permite seguir enviando notificaciones.'),
  h2('11.2 Lógica del umbral dinámico'),
  ...code(['umbral_superior = promedio_historico + 2 x desviacion_estandar',
    'umbral_inferior = promedio_historico - 2 x desviacion_estandar',
    'z = (valor_actual - promedio_historico) / desviacion_estandar']),
  p('Si los datos se distribuyen de forma aproximadamente normal, cerca del 95 % de las lecturas normales quedan dentro de promedio ± 2σ, así que un valor fuera de esa banda es una anomalía: ALTA si supera el límite superior y BAJA si cae por debajo del inferior. alertas_dinamicas.py lo calcula cada minuto, para cada variable, con las lecturas de las últimas 24 horas.'),
  tabla([{ t: 'Parámetro', w: 2600 }, { t: 'Valor', w: 1700 }, { t: 'Justificación', w: 5060 }], [
    ['Ventana', '24 h', 'Refleja el comportamiento reciente del aula'],
    ['K', '2 σ', 'Fórmula pedida; ≈ 95 % de los valores normales quedan dentro'],
    ['Mínimo de muestras', '20', 'Con menos datos la desviación no es confiable'],
    ['Piso de σ', '1 °C · 2 % · 50 lux', 'Resolución del sensor: evita alertas falsas por saltos de 1 °C del DHT11'],
    ['Cambio de nivel', '10 min', 'Las alertas recientes no entran al cálculo; si la anomalía persiste se toma como el nuevo normal'],
  ]),
  h2('11.3 Evidencia'),
  p('Con el sistema en marcha se ejecutó inyectar_anomalia.py, que inserta manualmente una lectura de 45 °C. En el siguiente ciclo el script la detectó y la registró en la consola, en alertas.log y en la tabla de alertas de Grafana:'),
  ...code(['2026-11-20 11:00:23 | ALERTA ALTA | Temperatura Aula A: 45.0 °C | banda normal [30.9, 32.1] °C | promedio 31.5, desviacion 0.32, n=38']),
  ...figura('s15_alerta.png', 'Ventana de alertas_dinamicas.py: banda por variable, estado y alertas detectadas.', 560),
  ...figura('s15_umbral_luz.png', 'Prueba con luminosidad: banda dinámica de 951 a 1.085 lux; al tapar la LDR la lectura cae a 17 lux.'),

  // ======================= 12 =======================
  h1('12. Patrones de diseño creacionales y estructurales'),
  p('Los patrones de diseño son soluciones probadas a problemas que se repiten al diseñar software orientado a objetos. Gamma, Helm, Johnson y Vlissides (GoF) catalogaron 23 en tres familias. Esta sección presenta los 5 creacionales y los 7 estructurales. Los marcados como “implementado” están en el código entregado; los demás se proponen para escalar AirUTS a todo el campus.'),
  tabla([{ t: 'Patrón', w: 1700 }, { t: 'Familia', w: 1300 }, { t: 'Estado', w: 1300 }, { t: 'Aplicación en AirUTS', w: 5060 }], [
    ['Singleton', 'Creacional', 'Implementado', 'NodoAirUTS::instancia(): un único nodo y un único cliente MQTT'],
    ['Factory Method', 'Creacional', 'Implementado', 'crearSensorClima(): crea el sensor de clima según TIPO_DHT'],
    ['Abstract Factory', 'Creacional', 'Propuesto', 'Familias de sensores: kit con ADS1115 vs kit básico con salida digital'],
    ['Builder', 'Creacional', 'Propuesto', 'Armar el mensaje de telemetría con campos opcionales'],
    ['Prototype', 'Creacional', 'Propuesto', 'Clonar el perfil de umbrales de un aula para crear otra'],
    ['Adapter', 'Estructural', 'Implementado', 'AdaptadorLDR (ADC → lux); ingesta.py (JSON de Adafruit → fila SQL)'],
    ['Bridge', 'Estructural', 'Implementado', 'Semaforo (qué mostrar) separado de Actuador (LED o buzzer)'],
    ['Composite', 'Estructural', 'Propuesto', 'Campus → bloque → aula: el estado de un bloque es el peor de sus aulas'],
    ['Decorator', 'Estructural', 'Propuesto', 'Agregar media móvil o compensación a un sensor sin modificarlo'],
    ['Facade', 'Estructural', 'Implementado', 'NodoAirUTS::actualizar(): el loop() es una sola línea'],
    ['Flyweight', 'Estructural', 'Propuesto', 'Perfiles de umbral compartidos por cientos de aulas'],
    ['Proxy', 'Estructural', 'Implementado', 'ProxyDHT: caché de 2 s y filtro de lecturas imposibles'],
  ]),
  h2('12.1 Patrones creacionales'),
  h3('Singleton (implementado)'),
  p('Garantiza una sola instancia con acceso global. Dos instancias del nodo abrirían dos conexiones MQTT con las mismas credenciales y el broker desconectaría una.'),
  ...code(['static NodoAirUTS &instancia() { static NodoAirUTS unico; return unico; }', 'void setup() { NodoAirUTS::instancia().iniciar(); }']),
  h3('Factory Method (implementado)'),
  p('Un solo método decide qué objeto crear. Cambiar el DHT11 por un DHT22 u otro sensor solo toca la fábrica, no el código que usa el sensor (principio abierto/cerrado).'),
  ...code(['ProxyDHT *crearSensorClima() { return new ProxyDHT(PIN_DHT, TIPO_DHT); }']),
  h3('Abstract Factory (propuesto)'),
  p('Crea familias de objetos compatibles. AirUTS tiene dos kits que no se deben mezclar: con ADS1115 (MQ-2 en ppm por I²C) y básico (MQ-2 por salida digital). Cada kit sería una fábrica con crearGas(), crearLuz() y crearRuido().'),
  h3('Builder (propuesto)'),
  p('Construye un objeto complejo paso a paso. El mensaje de telemetría tiene campos opcionales (el aire no se envía mientras el MQ-2 calienta); un TelemetriaBuilder con .clima(), .aire(), .ocupacion() y .construir() evita un método con muchos parámetros.'),
  h3('Prototype (propuesto)'),
  p('Crea objetos clonando uno existente. Al instalar AirUTS en un aula nueva se clona el perfil de un aula parecida (aula normal, laboratorio, auditorio) y solo se ajustan algunos umbrales.'),
  h2('12.2 Patrones estructurales'),
  h3('Adapter (implementado)'),
  p('Convierte una interfaz en la que el cliente espera. La lógica del semáforo y de las alertas trabaja en lux, pero el ADC entrega cuentas de 0 a 1023; AdaptadorLDR hace la conversión con el modelo del divisor y de la LDR. En el backend, ingesta.py adapta el JSON de Adafruit IO a filas de la tabla lecturas.'),
  ...code(['class AdaptadorLDR {', ' public:', '  float lux() { /* promedia el ADC, calcula R de la LDR y la convierte a lux */ }', '};']),
  h3('Bridge (implementado)'),
  p('Separa una abstracción de su implementación para que ambas varíen por separado. Semaforo decide qué mostrar según el nivel; Actuador sabe cómo encender un LED o un buzzer. Agregar un canal nuevo (relé, pantalla) no obliga a cambiar el semáforo.'),
  ...code(['class Actuador { public: virtual void poner(bool encendido) = 0; };', 'class Semaforo { Actuador *verde, *rojo, *buzzer; /* mostrar(nivel) */ };']),
  h3('Composite (propuesto)'),
  p('Trata igual a un objeto y a un grupo. El estado del campus o de un bloque se calcula igual que el de un aula: es el peor nivel entre sus hijos.'),
  h3('Decorator (propuesto)'),
  p('Agrega responsabilidades sin modificar la clase. Por ejemplo, envolver el sensor de luz con un filtro de media móvil o con un registro en el monitor serial, combinándolos en tiempo de ejecución.'),
  h3('Facade (implementado)'),
  p('Ofrece una interfaz simple sobre un subsistema complejo. NodoAirUTS esconde sensores, semáforo, WiFi y MQTT; el programa principal queda en dos líneas.'),
  ...code(['void loop() { NodoAirUTS::instancia().actualizar(); }']),
  h3('Flyweight (propuesto)'),
  p('Comparte el estado repetido entre muchos objetos. Con cientos de aulas, todas las de un mismo tipo comparten un único objeto de perfil (umbrales, colores); solo la lectura actual es propia de cada aula.'),
  h3('Proxy (implementado)'),
  p('Un sustituto controla el acceso al objeto real. El DHT11 no admite más de una lectura por segundo; ProxyDHT devuelve el último valor si la lectura anterior fue hace menos de 2 s y descarta valores imposibles. Además, el cliente MQTT actúa como proxy remoto del broker.'),
  ...code(['bool leer(float &t, float &h) override {', '  if (millis() - ultima >= 2000) { /* lee el DHT real y valida */ }', '  t = this->t; h = this->h; return !isnan(t);', '}']),

  // ======================= 13 =======================
  h1('13. Plan de pruebas'),
  p('La columna Resultado se completa con la evidencia de la demostración final.'),
  tabla([{ t: 'ID', w: 600 }, { t: 'Prueba', w: 3000 }, { t: 'Resultado esperado', w: 3800 }, { t: 'Resultado', w: 1960 }], [
    ['P1', 'Encender el nodo', 'IP, MAC y RSSI en el serial; estado-a = online; LED verde parpadea mientras calienta el MQ-2', 'Cumple: WiFi OK, IP 10.126.37.57, RSSI −48 dBm; MQTT conectado; recupera el estado de los interruptores; aire «calen» 2 min'],
    ['P2', 'Calentar el DHT11 con la mano', 'Temperatura > 28 °C → LED rojo parpadea; > 32 °C → rojo fijo y buzzer a los 30 s', 'Cumple'],
    ['P3', 'Acercar alcohol o el gas de un encendedor (sin llama) al MQ-2', 'aire-a = 1, nivel CRÍTICO', 'Cumple: con gas de encendedor (sin llama) aire = MALO, nivel CRITICO (aire) y publica aire-a = 1; al retirarlo vuelve solo'],
    ['P4', 'Pasar la mano frente al HC-SR04', 'Cuenta un paso; ocupacion-a = 1', 'Cumple'],
    ['P5', 'Interruptor led-rojo en el celular', 'El LED rojo se enciende y el serial muestra el comando', 'Cumple: «>> Comando remoto: LED rojo ENCENDIDO» y LED encendido'],
    ['P6', 'Interruptor buzzer en OFF', 'El buzzer se apaga y la alarma queda silenciada 10 min', 'Cumple: ON suena; OFF «APAGADO (alarma silenciada 10 min)»'],
    ['P7', 'Desconectar el nodo', 'El broker publica offline en estado-a (LWT)', 'Cumple'],
    ['P8', 'Cortar y restablecer el WiFi', 'El semáforo sigue funcionando y el nodo reconecta solo', 'Cumple'],
    ['P9', 'Reiniciar el PC', 'Los datos persisten en SQLite', 'Cumple: 282 → 282 lecturas (sem. 14)'],
    ['P10', 'Inyectar 45 °C', 'ALERTA ALTA en consola, alertas.log y Grafana', 'Cumple: banda 30,9–32,1 °C (sem. 15)'],
  ]),

  // ======================= 14 =======================
  h1('14. Seguridad, limitaciones y trabajo futuro'),
  pb('Seguridad. ', 'La conexión a Adafruit IO está autenticada con usuario y AIO Key. Las credenciales del firmware van en la sección 0 de AirUTS_nodo.ino (o en secrets.h) y las del backend en secrets_local.py; antes de entregar o subir el código se reemplazan por valores de ejemplo, y los archivos de credenciales están en .gitignore. Para una instalación real se propone MQTT con TLS (puerto 8883), un broker propio en la red de las UTS con usuario por nodo y validar cada comando recibido.'),
  p([r('Limitaciones.', { bold: true })]),
  ...vin([
    'El MQ-2 sin ADS1115 solo indica si hay humo o gas por encima del umbral del potenciómetro; no mide concentración en ppm ni CO₂ (para eso se requeriría un MQ-135 o un sensor NDIR).',
    'El DHT11 tiene resolución de 1 °C y precisión de ±2 °C; al arrancar entrega lecturas erróneas, que se filtran.',
    'La LDR da lux aproximados; no es un luxómetro calibrado.',
    'El Aula B es simulada porque el equipo cuenta con un solo nodo.',
    'El plan gratuito de Adafruit IO limita a 30 datos por minuto y 10 feeds; el de IFTTT ya no permite notificaciones.',
  ]),
  p([r('Trabajo futuro.', { bold: true })]),
  ...vin([
    'Agregar un ADS1115 y un MQ-135 o sensor NDIR para medir CO₂, y un micrófono para el ruido, como se planteó en AirUTS v1.',
    'Instalar un segundo nodo real para el Aula B y escalar con la jerarquía bloque/aula (Composite).',
    'Migrar el histórico a InfluxDB con docker-compose y enviar alertas por Telegram o correo.',
    'Reemplazar el DHT11 por un DHT22 o SHT31 cambiando solo la fábrica del sensor de clima.',
  ]),

  // ======================= 15 =======================
  h1('15. Conclusiones'),
  ...vin([
    'AirUTS integra en un solo sistema lo trabajado durante el semestre: sensores, monitor serial, lógica de control, WiFi, MQTT, plataforma en la nube, almacenamiento, visualización y alertas.',
    'Tomar la decisión de alarmar en el borde hace que el semáforo funcione sin internet, mientras la nube agrega monitoreo y control remoto.',
    'El almacenamiento local en SQLite resolvió el límite de retención de Adafruit IO y demostró persistencia tras reiniciar el servidor.',
    'El umbral dinámico detecta anomalías relativas al comportamiento normal de cada aula, algo que un umbral fijo no puede hacer; las pruebas llevaron a dos mejoras: piso de σ por resolución del sensor y adaptación a cambios sostenidos.',
    'Los patrones de diseño hicieron el firmware más ordenado y extensible: el loop() quedó en una línea, el sensor de clima se cambia en un solo lugar y nuevos actuadores no afectan al semáforo.',
  ]),

  // ======================= Anexo =======================
  h1('Anexo A. Guion del video de demostración (máx. 3 min)'),
  tabla([{ t: 'Tiempo', w: 1200 }, { t: 'Qué mostrar', w: 8160 }], [
    ['0:00–0:20', 'Presentación: AirUTS, integrantes y problema (disconfort no medido en las aulas)'],
    ['0:20–0:50', 'Montaje físico: señalar DHT11, LDR, MQ-2, HC-SR04, LEDs y buzzer; monitor serial con la tabla'],
    ['0:50–1:20', 'Semáforo: calentar el DHT11 con la mano (LED rojo), pasar la mano por el HC-SR04 (ocupado)'],
    ['1:20–1:50', 'Celular: dashboard de Adafruit IO; encender el LED rojo y el buzzer con los interruptores'],
    ['1:50–2:30', 'Grafana: gauges, tendencia, comparativa A vs B, tabla diaria; cambiar la variable interactiva'],
    ['2:30–3:00', 'Alerta dinámica: doble clic en inyectar_anomalia.bat y mostrar ALERTA ALTA en la consola y en Grafana'],
  ]),
  h1('Anexo B. Repositorio'),
  ...code(['airuts/', '├── firmware/AirUTS_nodo/      firmware final + secrets.example.h', '├── firmware/historico/        código de las semanas 7 a 15', '├── backend/                   ingesta, simulador, alertas, consultas', '├── grafana/                   dashboard_airuts.json y lanzador', '└── docs/                      informe y evidencias']),

  // ======================= Referencias =======================
  h1('Referencias'),
  ...[
    'Adafruit Industries. (s. f.). Adafruit IO HTTP API. https://io.adafruit.com/api/docs/',
    'Adafruit Industries. (s. f.). Adafruit MQTT Library [Repositorio]. GitHub. https://github.com/adafruit/Adafruit_MQTT_Library',
    'Adafruit Industries. (s. f.). DHT11, DHT22 and AM2302 sensors. Adafruit Learning System. https://learn.adafruit.com/dht',
    'Al-Fuqaha, A., Guizani, M., Mohammadi, M., Aledhari, M., & Ayyash, M. (2015). Internet of Things: A survey on enabling technologies, protocols, and applications. IEEE Communications Surveys & Tutorials, 17(4), 2347–2376.',
    'Banks, A., & Gupta, R. (Eds.). (2014). MQTT Version 3.1.1. OASIS Standard. https://docs.oasis-open.org/mqtt/mqtt/v3.1.1/',
    'Espressif Systems. (s. f.). ESP8266EX datasheet. https://www.espressif.com/',
    'Fraser, S. (s. f.). SQLite data source for Grafana. https://grafana.com/grafana/plugins/frser-sqlite-datasource/',
    'Gamma, E., Helm, R., Johnson, R., & Vlissides, J. (1994). Design patterns: Elements of reusable object-oriented software. Addison-Wesley.',
    'Grafana Labs. (s. f.). Grafana documentation. https://grafana.com/docs/grafana/latest/',
    'Hanwei Electronics. (s. f.). MQ-2 semiconductor sensor for combustible gas [Hoja de datos]. https://www.pololu.com/file/0J309/MQ2.pdf',
    'Hanwei Electronics. (s. f.). Technical data MQ-135 gas sensor [Hoja de datos].',
    'HiveMQ. (2024). MQTT essentials. https://www.hivemq.com/mqtt-essentials/',
    'Montgomery, D. C., & Runger, G. C. (2014). Applied statistics and probability for engineers (6.ª ed.). Wiley.',
    'Python Software Foundation. (s. f.). sqlite3 — DB-API 2.0 interface for SQLite databases. https://docs.python.org/3/library/sqlite3.html',
  ].map(t => new Paragraph({ spacing: { after: 120, line: 280 }, indent: { left: 720, hanging: 720 }, children: [r(t)] })),
];

const H = (id, name, size, color, before, lvl) => ({ id, name, basedOn: 'Normal', next: 'Normal', quickFormat: true,
  run: { font: FONT, size, bold: true, color }, paragraph: { spacing: { before, after: 120 }, keepNext: true, outlineLevel: lvl } });
const doc = new Document({
  creator: 'Johann Camilo Martínez Serrano', title: 'AirUTS – Informe final del proyecto integrador IoT',
  features: { updateFields: true },
  styles: { default: { document: { run: { font: FONT, size: 22 } } },
    paragraphStyles: [H('Heading1', 'Heading 1', 30, AZUL, 360, 0), H('Heading2', 'Heading 2', 25, '2E75B6', 240, 1), H('Heading3', 'Heading 3', 22, '404040', 200, 2)] },
  numbering: { config: [
    { reference: 'vinetas', levels: [{ level: 0, format: LevelFormat.BULLET, text: '•', alignment: AlignmentType.LEFT, style: { paragraph: { indent: { left: 720, hanging: 360 } } } }] },
    ...Array.from({ length: 12 }, (_, i) => ({ reference: 'num' + i, levels: [{ level: 0, format: LevelFormat.DECIMAL, text: '%1.', alignment: AlignmentType.LEFT, style: { paragraph: { indent: { left: 720, hanging: 360 } } } }] })),
  ] },
  sections: [{
    properties: { page: { size: { width: 12240, height: 15840 }, margin: { top: 1440, bottom: 1440, left: 1440, right: 1440 } } },
    footers: { default: new Footer({ children: [new Paragraph({ alignment: AlignmentType.CENTER,
      children: [r('AirUTS · Proyecto integrador IoT (TSI519) · Página ', { size: 18, color: '808080' }), new TextRun({ children: [PageNumber.CURRENT], font: FONT, size: 18, color: '808080' })] })] }) },
    children: C,
  }],
});
Packer.toBuffer(doc).then(b => { fs.writeFileSync(path.join(__dirname, '..', 'AirUTS_Informe_Final_Martinez_Moreno.docx'), b); console.log('ok'); });
