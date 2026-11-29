with Ada.Text_IO;  use Ada.Text_IO;
with GNAT.Sockets; use GNAT.Sockets;

procedure Puerto is                   -- programa principal del puerto
   Cantidad_Barcos : constant := 3;   -- cuantos barcos se van a conectar


   -- ==================================================
   -- SECCION 1: EL ATRACADERO (semaforo)
   -- ==================================================
   -- Es el unico que sabe si el atracadero esta libre.
   -- Solicitar es el P y Liberar es el V.
   task Atracadero is                 -- semaforo del atracadero
      entry Solicitar (Id : String);  -- es el P
      entry Liberar (Id : String);    -- es el V
   end Atracadero;

   task body Atracadero is
      Libre : Boolean := True;        -- al principio no hay nadie
   begin

      -- ==================================================
      -- SEMAFORO: ATENDER PEDIDOS
      -- ==================================================
      -- El select espera un Solicitar o un Liberar.
      -- Si esta ocupado, quien pide Solicitar queda esperando.
      loop                            -- atiende pedidos para siempre
         select                       -- espera uno de los dos pedidos
            when Libre =>             -- solo deja entrar si esta libre
               accept Solicitar (Id : String) do
                  Libre := False;     -- queda ocupado
                  Put_Line ("ENTRA barco " & Id);
                  Flush;              -- muestra el texto enseguida
               end Solicitar;
         or
            accept Liberar (Id : String) do
               Libre := True;         -- queda libre
               Put_Line ("SALE barco " & Id);
               Flush;
            end Liberar;
         end select;
      end loop;
   end Atracadero;


   -- ==================================================
   -- SECCION 2: LOS ENCARGADOS (uno por barco)
   -- ==================================================
   -- Leen los mensajes de su barco y piden al Atracadero.
   -- Aqui solo se define como trabajan.
   task type Atencion is              -- una por cada barco conectado
      entry Iniciar (S : Socket_Type); -- recibe la conexion del barco
   end Atencion;

   task body Atencion is
      Conexion : Socket_Type;         -- conexion con su barco
      Canal    : Stream_Access;       -- por donde viajan los mensajes
   begin

      -- ==================================================
      -- RECIBIR LA CONEXION
      -- ==================================================
      -- El encargado espera hasta que le den su barco.
      -- La llamada a Iniciar esta al final del archivo (seccion 3).
      accept Iniciar (S : Socket_Type) do
         Conexion := S;               -- guarda la conexion
      end Iniciar;
      Canal := Stream (Conexion);     -- obtiene el canal

      -- ==================================================
      -- CONVERSACION CON EL BARCO
      -- ==================================================
      -- Primero lee el numero y despues cada pedido.
      -- Solo responde AUTORIZADO cuando consigue el atracadero.
      declare
         Id : constant String := String'Input (Canal); -- numero de barco
      begin
         loop
            declare
               Pedido : constant String := String'Input (Canal); -- espera
            begin
               if Pedido = "SOLICITAR" then
                  Atracadero.Solicitar (Id);   -- espera si esta ocupado
                  String'Output (Canal, "AUTORIZADO"); -- avisa que pase
               elsif Pedido = "LIBERAR" then
                  Atracadero.Liberar (Id);     -- libera el atracadero
               end if;
            end;
         end loop;
      end;
   end Atencion;

   Atenciones : array (1 .. Cantidad_Barcos) of Atencion; -- las 3 tasks
   Escucha, Conexion : Socket_Type;   -- socket que espera y conexion nueva
   Direccion : Sock_Addr_Type;        -- direccion de quien se conecta
begin

   -- ==================================================
   -- SECCION 3: PROGRAMA PRINCIPAL (recepcionista)
   -- ==================================================
   -- Primero prepara el puerto 5000 para recibir llamadas.
   -- Despues acepta 3 barcos y le entrega cada uno a un encargado.
   Create_Socket (Escucha);           -- crea el socket
   Bind_Socket (Escucha, (Family_Inet, Any_Inet_Addr, 5000)); -- puerto 5000
   Listen_Socket (Escucha);           -- empieza a escuchar
   for I in Atenciones'Range loop     -- una vuelta por barco
      Accept_Socket (Escucha, Conexion, Direccion); -- espera un barco
      Atenciones (I).Iniciar (Conexion); -- se lo pasa a su task
   end loop;
end Puerto;
