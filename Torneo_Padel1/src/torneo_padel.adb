with Ada.Text_IO; use Ada.Text_IO;
with Ada.Numerics.Discrete_Random;
with Ada.Characters.Latin_1;

procedure Torneo_Padel is

    Cantidad_Partidos : constant Integer := 8;
    Cantidad_Canchas  : constant Integer := 3;

    subtype Valor_Aleatorio is Integer range 1 .. 4;

    package Aleatorios is new
        Ada.Numerics.Discrete_Random (Valor_Aleatorio);

    task Coordinador is

        entry Solicitar_Partido (
            Id_Cancha      : in Positive;
            Hay_Partido    : out Boolean;
            Numero_Partido : out Integer;
            Pareja_1       : out Integer;
            Pareja_2       : out Integer
        );

        entry Informar_Resultado (
            Id_Cancha      : in Positive;
            Numero_Partido : in Positive;
            Ganador        : in Positive
        );

    end Coordinador;

    task type Cancha (Id_Cancha : Positive);

    Cancha_1 : Cancha (1);
    Cancha_2 : Cancha (2);
    Cancha_3 : Cancha (3);

    task body Coordinador is

        Siguiente_Partido   : Integer := 1;
        Partidos_Terminados : Integer := 0;
        Canchas_Finalizadas : Integer := 0;

    begin

        while Canchas_Finalizadas < Cantidad_Canchas loop

            select

                accept Solicitar_Partido (
                    Id_Cancha      : in Positive;
                    Hay_Partido    : out Boolean;
                    Numero_Partido : out Integer;
                    Pareja_1       : out Integer;
                    Pareja_2       : out Integer
                ) do

                    if Siguiente_Partido <= Cantidad_Partidos then

                        Hay_Partido := True;

                        Numero_Partido := Siguiente_Partido;

                        Pareja_1 := (Siguiente_Partido * 2) - 1;
                        Pareja_2 := Siguiente_Partido * 2;

                        Put_Line (
                                  "Coordinador:"&
                                    Ada.Characters.Latin_1.LF & "Partido" &
                            Integer'Image (Numero_Partido) &
                            " asignado a Cancha" &
                                    Integer'Image (Id_Cancha) &
                                    Ada.Characters.Latin_1.LF &
                            "Pareja" &
                            Integer'Image (Pareja_1) &
                            " vs Pareja" &
                            Integer'Image (Pareja_2) &Ada.Characters.Latin_1.LF
                        );

                        Siguiente_Partido := Siguiente_Partido + 1;

                    else

                        Hay_Partido := False;

                        Numero_Partido := 0;
                        Pareja_1 := 0;
                        Pareja_2 := 0;

                        Canchas_Finalizadas := Canchas_Finalizadas + 1;

                        Put_Line (
                            "Coordinador:" &Ada.Characters.Latin_1.LF& "Cancha" &
                            Integer'Image (Id_Cancha) &
                            " no tiene mas partidos." & Ada.Characters.Latin_1.LF
                        );

                    end if;

                end Solicitar_Partido;

            or

                accept Informar_Resultado (
                    Id_Cancha      : in Positive;
                    Numero_Partido : in Positive;
                    Ganador        : in Positive
                ) do

                    Partidos_Terminados := Partidos_Terminados + 1;

                    Put_Line (
                        "Coordinador recibio resultado del Partido" &
                        Integer'Image (Numero_Partido) &
                        " de Cancha" &
                        Integer'Image (Id_Cancha) &
                        ". Gano Pareja" &
                        Integer'Image (Ganador) & Ada.Characters.Latin_1.LF
                    );

                end Informar_Resultado;

            end select;

        end loop;

        if Partidos_Terminados = Cantidad_Partidos then

            Put_Line ("Todos los partidos han finalizado.");
            Put_Line ("Torneo terminado.");

        else

            Put_Line ("ERROR: No finalizaron los 8 partidos.");

        end if;

    end Coordinador;


    task body Cancha is

        Hay_Partido : Boolean;
        Mi_Partido  : Integer;
        Pareja_1    : Integer;
        Pareja_2    : Integer;

        Ganador : Positive;

        Generador : Aleatorios.Generator;
        Valor     : Valor_Aleatorio;
        Duracion  : Valor_Aleatorio;

    begin

        Aleatorios.Reset (Generador, Id_Cancha);

        loop

            Put_Line (
                "Cancha" & Integer'Image (Id_Cancha) &
                " solicita un partido." & Ada.Characters.Latin_1.LF
            );

            Coordinador.Solicitar_Partido (
                Id_Cancha,
                Hay_Partido,
                Mi_Partido,
                Pareja_1,
                Pareja_2
            );

            if not Hay_Partido then
                exit;
            end if;

            Put_Line (
                "Cancha" & Integer'Image (Id_Cancha) &
                " esta disputando el Partido" &
                Integer'Image (Mi_Partido) &
                ": Pareja" & Integer'Image (Pareja_1) &
                        " vs Pareja" & Integer'Image (Pareja_2) &
                        Ada.Characters.Latin_1.LF
            );

            Duracion := Aleatorios.Random (Generador);

            delay Duration (Duracion);

            Valor := Aleatorios.Random (Generador);

            if Valor <= 2 then
                Ganador := Pareja_1;
            else
                Ganador := Pareja_2;
            end if;

            Put_Line (
                "Cancha" & Integer'Image (Id_Cancha) &
                " finalizo el Partido" &
                Integer'Image (Mi_Partido) &
                ". Ganador: Pareja" &
                        Integer'Image (Ganador) &
                        Ada.Characters.Latin_1.LF
            );

            Coordinador.Informar_Resultado (
                Id_Cancha,
                Mi_Partido,
                Ganador
            );

        end loop;

        Put_Line ( "----------------------------------------------" &
            "Cancha" & Integer'Image (Id_Cancha) &
                     " finalizo su trabajo." &
                     "----------------------------------------------"
        );

    end Cancha;

begin

    null;

end Torneo_Padel;
