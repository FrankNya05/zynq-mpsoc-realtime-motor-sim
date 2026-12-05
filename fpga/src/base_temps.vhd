--------------------------------------------------------------------------------
-- base_temps.vhd
-- Projet GEI1093 - Base de temps commune du FPGA
--
-- A partir de l'horloge de 100 MHz (periode 10 ns), ce bloc fabrique :
--   top_200ns : une impulsion toutes les 200 ns (debut d'un pas electrique)
--   top_10us  : une impulsion toutes les 10 us  (debut d'un pas mecanique/controle)
--   top_mli   : une impulsion toutes les 50 us  (debut d'une periode MLI)
--   cpt_mli   : numero du pas electrique dans la periode MLI (0 a 249)
--
-- Chaque impulsion dure exactement une periode d'horloge.
-- Reset synchrone, actif a l'etat bas (meme convention que l'exemple fourni).
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;

entity base_temps is
    generic (
        N_CLK_PAR_PAS  : positive := 20;   -- 20 x 10 ns  = 200 ns
        N_PAS_PAR_10US : positive := 50;   -- 50 x 200 ns = 10 us
        N_PAS_PAR_MLI  : positive := 250   -- 250 x 200 ns = 50 us (20 kHz)
    );
    port (
        clk       : in  std_logic;
        resetn    : in  std_logic;
        top_200ns : out std_logic;
        top_10us  : out std_logic;
        top_mli   : out std_logic;
        cpt_mli   : out unsigned(7 downto 0)
    );
end base_temps;

architecture rtl of base_temps is

    -- Compteur de coups d'horloge a l'interieur d'un pas de 200 ns
    signal cpt_clk  : integer range 0 to N_CLK_PAR_PAS - 1  := 0;
    -- Compteur de pas de 200 ns a l'interieur d'une fenetre de 10 us
    signal cpt_10us : integer range 0 to N_PAS_PAR_10US - 1 := 0;
    -- Compteur de pas de 200 ns a l'interieur d'une periode MLI
    signal cpt_pwm  : integer range 0 to N_PAS_PAR_MLI - 1  := 0;

begin

    process(clk)
    begin
        if rising_edge(clk) then
            if resetn = '0' then
                cpt_clk   <= 0;
                cpt_10us  <= 0;
                cpt_pwm   <= 0;
                top_200ns <= '0';
                top_10us  <= '0';
                top_mli   <= '0';
            else
                -- Par defaut, aucune impulsion
                top_200ns <= '0';
                top_10us  <= '0';
                top_mli   <= '0';

                if cpt_clk = N_CLK_PAR_PAS - 1 then
                    -- Dernier coup d'horloge du pas : un nouveau pas commence
                    cpt_clk   <= 0;
                    top_200ns <= '1';

                    -- Fenetre de 10 us
                    if cpt_10us = N_PAS_PAR_10US - 1 then
                        cpt_10us <= 0;
                        top_10us <= '1';
                    else
                        cpt_10us <= cpt_10us + 1;
                    end if;

                    -- Periode MLI de 50 us
                    if cpt_pwm = N_PAS_PAR_MLI - 1 then
                        cpt_pwm <= 0;
                        top_mli <= '1';
                    else
                        cpt_pwm <= cpt_pwm + 1;
                    end if;
                else
                    cpt_clk <= cpt_clk + 1;
                end if;
            end if;
        end if;
    end process;

    cpt_mli <= to_unsigned(cpt_pwm, cpt_mli'length);

end rtl;
