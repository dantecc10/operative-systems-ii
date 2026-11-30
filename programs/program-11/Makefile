# Programa 11 - Estadisticos distribuidos con cuatro programas RPC.
# Generado con rpcgen sobre TIRPC (-ltirpc).

RPCGEN = rpcgen
RPCGENFLAGS =

CFLAGS ?= -O2 -Wall -Wextra
LDLIBS += -ltirpc

SOURCES_X = estadisticos.x
# Solo los archivos creados por rpcgen se consideran TARGETS; "clean" no
# debe borrar las fuentes escritas a mano (cliente.c y servicio_*.c).
TARGETS = estadisticos.h estadisticos_clnt.c estadisticos_svc.c estadisticos_xdr.c

SERVICIOS = servicio_promedio servicio_moda servicio_varianza servicio_mediana
BINARIOS = cliente $(SERVICIOS)

OBJ_CLIENTE = cliente.o estadisticos_clnt.o estadisticos_xdr.o
OBJ_SERVICIO = $(SERVICIOS:=.o) estadisticos_xdr.o
OBJECTS = $(OBJ_CLIENTE) $(SERVICIOS:=.o)

# rpcgen deja "register int32_t *buf;" sin usar en el xdr generado.
# La supresion se aplica solo a ese archivo generado, no al codigo propio.
XDR_CFLAGS = -Wno-unused-variable

.PHONY: all clean

all: $(BINARIOS)

$(TARGETS) &: $(SOURCES_X)
	$(RPCGEN) $(RPCGENFLAGS) $(SOURCES_X)

estadisticos_xdr.o: estadisticos_xdr.c estadisticos.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(XDR_CFLAGS) -c -o $@ $<

$(OBJ_CLIENTE) $(SERVICIOS:=.o): estadisticos.h

cliente: $(OBJ_CLIENTE)
	$(LINK.c) -o $@ $(OBJ_CLIENTE) $(LDLIBS)

servicio_%: servicio_%.o estadisticos_xdr.o
	$(LINK.c) -o $@ servicio_$*.o estadisticos_xdr.o $(LDLIBS)

clean:
	$(RM) core $(TARGETS) $(OBJECTS) $(BINARIOS)
