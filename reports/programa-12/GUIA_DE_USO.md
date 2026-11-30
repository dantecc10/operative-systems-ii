# Guía de uso — Programa 12: red de 4 nodos con tolerancia a fallos

Guía práctica para levantarlo, entenderlo y presentarlo. **No necesitas leer el
reporte para usarlo.**

---

## 0. Qué es, en 30 segundos

Son **4 máquinas (nodos) que hablan por red** dentro de Docker:

- Una de ellas es el **servidor** y las otras tres son **clientes**.
- Los clientes envían mensajes al servidor; el servidor los reenvía y responde
  con un `ACK`.
- Todos se vigilan con **heartbeats** (un "hago ping" cada 2 s).
- **Si el servidor se apaga, otro nodo se convierte en servidor solo** y la
  comunicación continúa. Eso es la *tolerencia a fallos*.

El servidor siempre es **el nodo con el ID más bajo entre los que siguen
vivos**: al arrancar es `N#1`; si `n1` cae, pasa a ser `N#2`; si también cae
`n2`, será `N#3`.

Los IDs son 1, 2, 3 y 4 y cada nodo escucha en el puerto `7100 + ID`
(`7101`, `7102`, `7103`, `7104`).

---

## 1. Opción A — Sin Docker (lo más rápido para entenderlo)

Cuatro procesos en tu máquina, cada uno con su ID:

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-12
gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo

NODE_ID=1 ./nodo --auto > /tmp/n1.log 2>&1 & echo $! > /tmp/n1.pid
NODE_ID=2 ./nodo --auto > /tmp/n2.log 2>&1 & echo $! > /tmp/n2.pid
NODE_ID=3 ./nodo --auto > /tmp/n3.log 2>&1 & echo $! > /tmp/n3.pid
NODE_ID=4 ./nodo --auto > /tmp/n4.log 2>&1 & echo $! > /tmp/n4.pid
```

Mira lo que está pasando:

```bash
tail -f /tmp/n2.log
```

Deberías ver mensajes `HOLA desde N#2`, `ACK de servidor N#1` y `reenvio de N#3`.

**Provoca el fallo** (mata el servidor):

```bash
kill -TERM "$(cat /tmp/n1.pid)"
```

En unos 6 segundos, en el log del nodo 2 aparece:

```text
N#2: N#1 sin heartbeat por 6 s, marcado como caido
ASUMIENDO ROL DE SERVIDOR
```

Y los otros (`n3`, `n4`) cambian a `servidor activo N#2` y siguen recibiendo
`ACK de servidor N#2`.

Para terminar todo:

```bash
for i in 1 2 3 4; do kill -TERM "$(cat /tmp/n$i.pid)" 2>/dev/null; done
```

### Modo interactivo (para escribir mensajes a mano)

Sin `--auto`, el nodo espera que escribas:

```bash
NODE_ID=3 ./nodo
```

- `estado` → tabla de los 4 nodos (vivos/caídos y último heartbeat).
- `salir` → termina ese nodo.
- Cualquier otro texto → se envía como mensaje al servidor activo.

---

## 2. Opción B — Con Docker (la que se presenta)

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-12
docker compose up --build -d
```

Levanta 4 contenedores (`n1`, `n2`, `n3`, `n4`) en una red interna. El
Dockerfile compila `nodo.c` **dentro de la imagen**, así que no necesitas nada
instalado en tu máquina.

Mira los logs de un nodo:

```bash
docker compose logs -f n2
```

**Provoca el fallo** (detén el servidor):

```bash
docker compose stop n1
```

A los ~6 segundos, en el log de `n2`:

```text
N#2: N#1 sin heartbeat por 6 s, marcado como caido
ASUMIENDO ROL DE SERVIDOR
```

Y en los otros:

```bash
docker compose logs n3 n4
```

```text
N#3: servidor activo N#2
N#3 -> servidor N#2: HOLA desde N#3
N#3: ACK de servidor N#2: HOLA desde N#3
```

Para volver a levantarlo:

```bash
docker compose start n1
```

Y para apagar todo:

```bash
docker compose down
```

---

## 3. Guion de la presentación (5 minutos)

1. `docker compose up --build -d` y `docker compose ps`: cuatro contenedores.
2. `docker compose logs n2`: se ve que **N#1** es el servidor y que N#2, N#3 y
   N#4 le envían `HOLA` y reciben `ACK`.
3. **"Ahora mato el servidor"**: `docker compose stop n1`.
4. `docker compose logs n2`: a los 6 s aparece `ASUMIENDO ROL DE SERVIDOR`.
5. `docker compose logs n3`: ahora dicen `servidor activo N#2` y reciben
   `ACK de servidor N#2`: **la comunicación nunca se detuvo**.
6. Extra: `docker compose start n1` y comprobar que N#1 vuelve a la mesa.

---

## 4. Cómo leer los logs

| Texto | Significado |
|---|---|
| `N#2: ACK de servidor N#1: HOLA desde N#2` | N#2 mandó un mensaje y N#1 confirmó |
| `N#3: reenvio de N#2: HOLA desde N#2` | N#2 recibio un mensaje de N#1 y N#3 también lo vio |
| `N#2: N#1 sin heartbeat por 6 s, marcado como caido` | N#2 lleva 6 s sin noticias de N#1 |
| `ASUMIENDO ROL DE SERVIDOR` | ese nodo toma el papel de servidor |
| `servidor activo N#2` | a partir de ahora el servidor es N#2 |
| `[SERVIDOR N#2] recibido de N#3: ...` | el nodo N#2 ya está sirviendo |

---

## 5. Problemas frecuentes

**`permission denied while trying to connect to the docker API`**
El daemon exige privilegios: `sudo docker compose up --build -d`.

**`port is already allocated`**
Los puertos 7101–7104 están ocupados (¿tienes otro stack corriendo?):
`sudo ss -ltnp | grep 710`. Puedes cambiar el rango con
`PUERTO_BASE=7200` editando el `environment` de los cuatro servicios del
compose, o levantarlo sin Docker (opción A).

**Sale `no se pudo resolver n1:7101` en los logs**
Es **normal y no es un error**: el contenedor `n1` está detenido y por eso su
nombre ya no existe en el DNS interno de Docker. Los demás nodos lo reintentan
en cada ciclo y siguen funcionando; a los ~6 s lo marcan como caído y eligen
servidor nuevo. Si lo ves sin haber parado ningún nodo, revisa que los cuatro
estén en la misma red: `docker network inspect program-12_red_programa12`.

**No aparece `ASUMIENDO ROL DE SERVIDOR`**
Tarda ~6 s (el umbral de expiración del heartbeat). Espera un poco más, o mira
el log completo: `docker compose logs n2`.

**¿Los nodos se ven entre sí?**
En Docker se resuelven por nombre (`n1`…`n4`) gracias a la red interna; por
eso el compose fija `NODO_HOST: "n%d"`. Sin Docker, `NODO_HOST` vale
`127.0.0.1` y cada nodo habla con los otros por su puerto.

**Quiero ver el estado de los nodos**
Con Docker: `docker compose exec n3 ./nodo estado` no aplica (el nodo corre en
modo `--auto`); lo ves en los logs. Sin Docker: escribe `estado` en la
terminal del nodo.

---

## 6. Cheat sheet

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-12

# Con Docker
docker compose up --build -d      # levantar los 4 nodos
docker compose ps                 # ver los 4 contenedores
docker compose logs -f n2         # seguir el log de un nodo
docker compose stop n1            # matar el SERVIDOR (y ver el failover)
docker compose start n1           # volver a levantarlo
docker compose down               # apagar todo

# Sin Docker
gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
NODE_ID=1 ./nodo --auto > /tmp/n1.log 2>&1 &
kill -TERM "$(cat /tmp/n1.pid)"    # provocar el failover
```
