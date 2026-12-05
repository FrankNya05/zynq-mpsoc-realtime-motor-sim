--------------------------------------------------------------------------------
-- buck_top.vhd
-- Projet GEI1093 - Modele electrique complet du FPGA (point 1.1 de l'enonce)
--
-- Assemble les trois blocs deja valides separement :
--   base_temps : tops de 200 ns, 10 us et 50 us
--   gen_mli    : commande de l'interrupteur S a 20 kHz
--   buck_coeur : calcul du convertisseur buck, un pas toutes les 200 ns
--
-- Entrees  : rapport cyclique (0 a 250) et f.c.e.m. e du moteur.
-- Sorties  : etat du buck (-iL, vC, ia), etat de la diode, et les tops
--            utiles aux processeurs.
-- Aucune logique nouvelle ici : seulement des fils entre les blocs.
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;
use work.buck_coeffs_pkg.all;

entity buck_top is
    port (
        clk        : in  std_logic;              -- 100 MHz
        resetn     : in  std_logic;              -- reset synchrone, actif a l'etat bas
        rapport_in : in  unsigned(7 downto 0);   -- rapport cyclique demande, 0..250
        e          : in  t_etat;                 -- f.c.e.m. [V], 32 bits apres la virgule
        x_il_neg   : out t_etat;                 -- -iL [A]
        x_vc       : out t_etat;                 -- vC [V]
        x_ia       : out t_etat;                 -- ia [A]
        sw_diode   : out std_logic;              -- '1' = diode passante
        gw         : out std_logic;              -- '1' = S ferme
        rapport    : out unsigned(7 downto 0);   -- rapport cyclique applique
        pret       : out std_logic;              -- nouvel etat disponible (toutes les 200 ns)
        top_200ns  : out std_logic;
        top_10us   : out std_logic;              -- debut d'un pas de 10 us
        top_mli    : out std_logic               -- debut d'une periode MLI de 50 us
    );
end buck_top;

architecture rtl of buck_top is

    signal s_top_200ns : std_logic;
    signal s_top_mli   : std_logic;
    signal s_cpt_mli   : unsigned(7 downto 0);
    signal s_gw        : std_logic;

begin

    u_base : entity work.base_temps
        port map (
            clk       => clk,
            resetn    => resetn,
            top_200ns => s_top_200ns,
            top_10us  => top_10us,
            top_mli   => s_top_mli,
            cpt_mli   => s_cpt_mli
        );

    u_mli : entity work.gen_mli
        port map (
            clk        => clk,
            resetn     => resetn,
            top_mli    => s_top_mli,
            cpt_mli    => s_cpt_mli,
            rapport_in => rapport_in,
            rapport    => rapport,
            gw         => s_gw
        );

    u_coeur : entity work.buck_coeur
        port map (
            clk       => clk,
            resetn    => resetn,
            top_200ns => s_top_200ns,
            gw        => s_gw,
            e         => e,
            x_il_neg  => x_il_neg,
            x_vc      => x_vc,
            x_ia      => x_ia,
            sw_diode  => sw_diode,
            pret      => pret
        );

    gw        <= s_gw;
    top_200ns <= s_top_200ns;
    top_mli   <= s_top_mli;

end rtl;
