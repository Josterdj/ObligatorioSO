with Ada.Text_IO;  use Ada.Text_IO;
with GNAT.Sockets; use GNAT.Sockets;
with Ada.Numerics.Float_Random; use Ada.Numerics.Float_Random; -- azar
with Ada.Environment_Variables; use Ada.Environment_Variables; -- config

procedure Barco is                    -- programa de un barco

   -- ==================================================
   -- SECCION 1: DATOS DEL BARCO
   -- ==================================================
   -- Su numero y a quien llamar se leen de afuera.
   -- Asi el mismo programa sirve para los 3 barcos.
   Id   : constant String := Value ("BARCO_ID", "1");  -- numero de barco
   Host : constant String := Value ("PUERTO_HOST", "localhost"); -- a quien llamar
   Gen      : Generator;              -- generador de numeros al azar
   Conexion : Socket_Type;            -- socket del barco
   Canal    : Stream_Access;          -- por donde viajan los mensajes


   -- ==================================================
   -- SECCION 2: FUNCIONES AUXILIARES
   -- ==================================================
   -- Informar imprime y Esperar hace una pausa al azar.
   procedure Informar (Texto : String) is -- imprime con el numero de barco
   begin
      Put_Line ("Barco " & Id & " " & Texto);
      Flush;                          -- muestra el texto enseguida
   end Informar;

   procedure Esperar is               -- pausa de 1 a 3 segundos
   begin
      delay Duration (1.0 + 2.0 * Random (Gen));
   end Esperar;
begin

   -- ==================================================
   -- SECCION 3: CONECTARSE AL PUERTO
   -- ==================================================
   -- Se hace una sola vez y la conexion queda abierta.
   -- Si el puerto no esta listo, reintenta cada segundo.
   Reset (Gen);                       -- inicia el azar
   loop                               -- reintenta hasta conectarse
      begin
         Create_Socket (Conexion);    -- crea el socket
         Connect_Socket (Conexion,    -- llama al puerto
           (Family_Inet, Addresses (Get_Host_By_Name (Host), 1), 5000));
         exit;                        -- se conecto: sale del loop
      exception
         when Socket_Error | Host_Error => -- el puerto aun no esta listo
            Close_Socket (Conexion);  -- descarta el intento
            delay 1.0;                -- espera y reintenta
      end;
   end loop;
   Canal := Stream (Conexion);        -- obtiene el canal
   String'Output (Canal, Id);         -- se presenta


   -- ==================================================
   -- SECCION 4: RUTINA DEL BARCO
   -- ==================================================
   -- Navega, pide, espera, usa y libera, siempre en ese orden.
   -- Mientras espera la respuesta queda detenido en String'Input.
   loop                               -- comportamiento del barco
      Informar ("navega");
      Esperar;
      Informar ("solicita el atracadero");
      String'Output (Canal, "SOLICITAR"); -- pide entrar (P)
      if String'Input (Canal) = "AUTORIZADO" then -- espera la respuesta
         Informar ("usa el atracadero");
         Esperar;
         Informar ("abandona el atracadero");
         String'Output (Canal, "LIBERAR"); -- avisa que se va (V)
      end if;
   end loop;
end Barco;
